#include <initializer_list>
#include "ui_kinetic.h"
#include "indicator_blink.h"
#include "air6_settings.h"
#include "ota.h"
#include <lvgl.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>

LV_FONT_DECLARE(dash_text_12);
LV_FONT_DECLARE(dash_text_16);
LV_FONT_DECLARE(dash_speed_84);
LV_FONT_DECLARE(dash_heading_20);
LV_FONT_DECLARE(dash_v16);
LV_FONT_DECLARE(dash_v22);
LV_FONT_DECLARE(dash_v32);
LV_FONT_DECLARE(dash_v96);

namespace {
constexpr uint32_t BG = 0x06090d;
constexpr uint32_t SURFACE = 0x141C26;
constexpr uint32_t SURFACE_HIGH = 0x202B37;
constexpr uint32_t HAIRLINE = 0x2B3847;
constexpr uint32_t TEXT_DARK = 0x07141B;
constexpr uint32_t TEXT = 0xF5F8FF;
constexpr uint32_t MUTED = 0xA7B4C3;
constexpr uint32_t UNAVAILABLE = 0x788797;
constexpr uint32_t TRACK = 0x263645;
constexpr uint32_t GREEN = 0x58F1AF;
struct Palette { uint32_t ice, transition, warm; };
constexpr Palette PRO{0x55D7FF, 0x7C9DFB, 0xB477FF};
constexpr Palette SPORT{0x54DAF2, 0xA8D8CF, 0xF6AF6D};
Palette palette = PRO;
constexpr Palette APEX{0x5EF0B7,0x68C4FF,0xF5C45A};
bool demo_enabled = false;
UiPreferences preferences{KineticTheme::Velocity,UiLanguage::English};
UiPreferences draft=preferences;
bool pending=false,can_settings=true;
Telemetry last_telemetry{};
IndicatorBlink indicatorBlink;
lv_obj_t* settings=nullptr;
lv_obj_t* choices[7]{};
const char* tr(const char* en,const char* de,const char* pl) {
    return preferences.language==UiLanguage::German?de:preferences.language==UiLanguage::Polish?pl:en;
}
bool apex(){return preferences.theme==KineticTheme::Apex;}


#if LV_FONT_MONTSERRAT_12
const lv_font_t* F12 = &dash_text_12;
const lv_font_t* FH20 = &dash_heading_20;
#else
const lv_font_t* F12 = LV_FONT_DEFAULT;
#endif
#if LV_FONT_MONTSERRAT_14
const lv_font_t* F14 = &lv_font_montserrat_14;
#else
const lv_font_t* F14 = LV_FONT_DEFAULT;
#endif
#if LV_FONT_MONTSERRAT_16
const lv_font_t* F16 = &dash_text_16;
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
    if(apex()){
        rect(p,9,44,240,220,0x101923,16);
        rect(p,257,44,214,106,0x141F2A,12);
        rect(p,257,157,214,107,0x141F2A,12);
        rect(p,9,272,462,44,0x111A24,10);
        for(int i=1;i<4;i++)line(p,{i*119,279},{i*119,310},HAIRLINE);
        line(p,{14,37},{466,37},HAIRLINE);
        rect(p,266,54,3,33,palette.ice,1);
        rect(p,266,167,3,33,palette.transition,1);
        rect(p,22,222,214,31,0x1B2935,8);
        return;
    }
    // Flat central sections and convex inset panels, all native LVGL draw tasks.
    rect(p,9,108,462,123,0x0C1521);
    const P upper[]={{151,78},{329,78},{365,108},{115,108}};
    const P lower[]={{9,230},{471,230},{422,264},{61,264}};
    polygon(p,upper,0x0C1521); polygon(p,lower,0x0C1521);
    const P left[]={{8,110},{67,49},{126,49},{160,88},{137,233},{62,257},{8,231}};
    const P right[]={{472,110},{413,49},{354,49},{320,88},{343,233},{418,257},{472,231}};
    polygon(p,left,0x141F2D); polygon(p,right,0x141F2D);
    stroke(p,left,0x2E4055); stroke(p,right,0x2E4055);
    const P leftInner[]={{14,113},{70,55},{123,55},{153,89},{132,229},{64,250},{14,227}};
    const P rightInner[]={{466,113},{410,55},{357,55},{327,89},{348,229},{416,250},{466,227}};
    stroke(p,leftInner,0x202E3C); stroke(p,rightInner,0x202E3C);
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
    polygon(p,mode,0x17232F);
    line(p,{180,7},{286,7},palette.transition,1); line(p,{286,7},{301,20},palette.warm,1);
    line(p,{14,36},{151,36},0x2D415D); line(p,{328,36},{466,36},0x2D415D);
    // Range hexagon.
    const P range[]={{163,234},{317,234},{327,246},{317,256},{163,256},{153,246}};
    polygon(p,range,0x172633); stroke(p,range,0x32465B);
    // Bottom statistics strip, split by slanted hairlines.
    const P foot[]={{7,273},{473,273},{466,319},{14,319}};
    polygon(p,foot,0x101A25);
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
    if(g->kind==5){
        // 30-segment circular instrument, with a bottom opening for the range.
        constexpr float PI=3.14159265358979323846f;
        for(int i=0;i<30;i++){
            const float a=(143.f+i*9.15f)*PI/180.f,b=a+6.6f*PI/180.f;
            const P x={120+int(93*cosf(a)),100+int(93*sinf(a))};
            const P y={120+int(93*cosf(b)),100+int(93*sinf(b))};
            line(p,x,y,i<g->count?mix(palette.ice,palette.transition,i,29):TRACK,5);
        }
    } else if(g->kind==3 || g->kind==4) {
        for(int i=0;i<10;i++)rect(p,i*17,0,14,7,i<g->count?(g->kind==3?palette.ice:palette.transition):TRACK,2);
    } else if(g->kind==2) {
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
    if(i.obj&&i.state!=state) {i.state=state; lv_obj_invalidate(i.obj);}
}
struct Ui {
    lv_obj_t* root=nullptr; lv_obj_t* background=nullptr;
    lv_obj_t* clock=nullptr; lv_obj_t* scale_max=nullptr; lv_obj_t* cruise=nullptr; lv_obj_t* mode=nullptr; lv_obj_t* speed=nullptr; lv_obj_t* speed_unit=nullptr;
    lv_obj_t* battery=nullptr; lv_obj_t* battery_label=nullptr; lv_obj_t* power=nullptr;
    lv_obj_t* volts=nullptr; lv_obj_t* amps=nullptr; lv_obj_t* range=nullptr;
    lv_obj_t* trip=nullptr; lv_obj_t* odo=nullptr; lv_obj_t* avg=nullptr; lv_obj_t* temp=nullptr;
} u;
void close_settings(){
    if(settings){lv_obj_delete(settings);settings=nullptr;}
}
enum class NetPage : uint8_t { None, Hub, Networks, Ota, DeleteCard, Confirm, Menu, Ble, Wifi, WifiForm, Details, Nfc, OtaConfirm, Appearance, VehicleConfirm, VehicleInfo, Advanced, LimitEditor, Peer };
NetPage netPage=NetPage::None;
lv_obj_t* net=nullptr;lv_obj_t* ssidInput=nullptr;lv_obj_t* passwordInput=nullptr;lv_obj_t* keyboard=nullptr;lv_obj_t* formError=nullptr;
lv_obj_t* detail_values[10]{};
lv_obj_t* vehicle_values[4]{};
lv_obj_t* vehicle_buttons[4][3]{};
lv_obj_t* lampChoices[2]{};
uint8_t lampChoice=0;
int reviewMode=-1;
lv_obj_t* config_values[7]{};
lv_obj_t* advanced_values[4]{};
lv_obj_t* limitField=nullptr;lv_obj_t* limitError=nullptr;
uint8_t limit_index=2;
char mphRequest[8]={};
lv_obj_t* bleTrace=nullptr;
constexpr uint8_t escIndex=3;
constexpr uint8_t restoreField=uint8_t(air6_settings::Field::Restore);
uint32_t reviewInitial=0;
constexpr uint8_t escField=uint8_t(air6_settings::Field::EscLimit);
static_assert(escField==uint8_t(air6_settings::Field::Limit1)+escIndex,"ESC editor index");
NetPage confirm_from=NetPage::Menu;
lv_obj_t* detail_status=nullptr;
uint8_t desired_field=0,desired_value=0;
UiNfcSnapshot nfcState{};
UiBleSnapshot bleState{};UiWifiSnapshot wifiState{};UiNetAction nextNet{};
uint8_t pageIndex=0;bool netAck=false,can_network=true,need_net_ack=false;
char formSsid[33]{};bool formSecured=false;
lv_obj_t* menuTime=nullptr;
void render_net();

void simple_net(lv_event_t*);
lv_obj_t* batteryTile=nullptr;
#include "velocity_style.inc"
void refresh_choice_styles(){
    for(int i=0;i<7;i++)if(choices[i])select_btn(choices[i],i<4?i==int(draft.theme):i-4==int(draft.language));
}
void choose(lv_event_t* e);
void settings_apply(lv_event_t*);
void vehicle_pick(lv_event_t* e);
void vehicle_commit(lv_event_t*);
void open_net(NetPage p){netPage=p;pageIndex=0;render_net();}
void close_net(){
    if(passwordInput)lv_textarea_set_text(passwordInput,"");
    if(net)lv_obj_delete(net);
    net=nullptr;
    batteryTile=nullptr;menuTime=nullptr;ssidInput=passwordInput=keyboard=formError=nullptr;limitField=limitError=bleTrace=nullptr;netPage=NetPage::None;netAck=false;
    memset(formSsid,0,sizeof(formSsid));formSecured=false;
}
void net_close(lv_event_t*){close_net();}

void net_back(lv_event_t*){
    switch(netPage){
      case NetPage::Peer:open_net(NetPage::Ble);return;
      case NetPage::Hub: case NetPage::Confirm:close_net();return;
      case NetPage::Nfc:if(nfcState.armed){UiNetAction a{};a.kind=UiNetKind::NfcCancel;if(nextNet.kind==UiNetKind::None)nextNet=a;}open_net(NetPage::Hub);return;
      case NetPage::LimitEditor:case NetPage::VehicleInfo:open_net(NetPage::Advanced);return;
      case NetPage::VehicleConfirm:open_net(confirm_from);return;
      case NetPage::Advanced:open_net(NetPage::Menu);return;
      case NetPage::WifiForm:open_net(NetPage::Networks);return;
      case NetPage::OtaConfirm:open_net(NetPage::Ota);return;
      case NetPage::Ota:case NetPage::Networks:open_net(NetPage::Wifi);return;
      case NetPage::DeleteCard:open_net(NetPage::Nfc);return;
      default:open_net(NetPage::Hub);return;
    }
}
void net_confirm(lv_event_t*){if(can_network){netAck=true;open_net(NetPage::Hub);}}
void net_open(lv_event_t* e){
    if(!can_network)return;
    NetPage p=static_cast<NetPage>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    if(need_net_ack&&!netAck){open_net(NetPage::Confirm);return;}
    // Explicit entry into the parked connectivity menu; if the scooter connects
    // without speed data, this menu may remain visible, but does not permit ride controls.
    netAck=true;if(p==NetPage::Appearance)draft=preferences;open_net(p);
}
bool queue_net(const UiNetAction& a){
    if(!can_network||(need_net_ack&&!netAck)||nextNet.kind!=UiNetKind::None)return false;
    nextNet=a;return true;
}
void simple_net(lv_event_t* e){UiNetAction a{};a.kind=static_cast<UiNetKind>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));a.session=bleState.session;if(queue_net(a)&&a.kind==UiNetKind::OtaInstall)open_net(NetPage::Ota);}
void ble_pick(lv_event_t* e){
    int i=static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    if(i<0||i>=bleState.count||bleState.connected||bleState.phase==UiRadioPhase::Scanning||bleState.phase==UiRadioPhase::Connecting)return;
    UiNetAction a{};a.kind=UiNetKind::BleConnect;memcpy(a.address,bleState.devices[i].address,sizeof(a.address));a.address_type=bleState.devices[i].address_type;
    queue_net(a);
}
void wifi_pick(lv_event_t* e){
    int i=static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    if(i<0||i>=wifiState.count||wifiState.phase==UiRadioPhase::Scanning||wifiState.phase==UiRadioPhase::Connecting)return;
    memcpy(formSsid,wifiState.networks[i].ssid,sizeof(formSsid));formSecured=wifiState.networks[i].secured;open_net(NetPage::WifiForm);
}
void wifi_manual(lv_event_t*){memset(formSsid,0,sizeof(formSsid));formSecured=false;open_net(NetPage::WifiForm);}
void input_focus(lv_event_t* e){if(keyboard)lv_keyboard_set_textarea(keyboard,static_cast<lv_obj_t*>(lv_event_get_target(e)));}
void wifi_submit(lv_event_t*){
    const char* ssid=lv_textarea_get_text(ssidInput),*pass=lv_textarea_get_text(passwordInput);
    if(!ui_wifi_credentials_valid(ssid,pass)||(formSecured&&!pass[0])){
        set_label(formError,tr("SSID: 1-32 bytes, password: 8-63 (or open)","SSID: 1-32 Bytes, Passwort: 8-63 (oder offen)","SSID: 1-32 bajty, hasło: 8-63 (lub otwarta)"),0xF6AF6D);return;
    }
    UiNetAction a{};a.kind=UiNetKind::WifiConnect;std::memcpy(a.ssid,ssid,strlen(ssid)+1);std::memcpy(a.password,pass,strlen(pass)+1);
    if(queue_net(a)){lv_textarea_set_text(passwordInput,"");memset(&a,0,sizeof(a));open_net(NetPage::Wifi);}else memset(&a,0,sizeof(a));
}
lv_obj_t* input_field(int x,int y,int w,int h,const char* text,bool hidden){
    auto* a=lv_textarea_create(net);lv_obj_set_pos(a,x,y);lv_obj_set_size(a,w,h);lv_textarea_set_one_line(a,true);
    lv_textarea_set_max_length(a,hidden?63:32);lv_textarea_set_password_mode(a,hidden);
    lv_obj_set_style_bg_color(a,lv_color_hex(SURFACE_HIGH),0);lv_obj_set_style_radius(a,3,0);lv_obj_set_style_text_color(a,lv_color_hex(TEXT),0);lv_obj_set_style_text_font(a,F16,0);
    lv_obj_set_style_border_color(a,lv_color_hex(silver),0);lv_obj_set_style_border_width(a,1,0);lv_textarea_set_text(a,text);
    lv_obj_add_event_cb(a,input_focus,LV_EVENT_CLICKED,nullptr);return a;
}
const char* phase_text(UiRadioPhase phase,bool connected){
    if(connected)return tr("Connected","Verbunden","Połączono");
    switch(phase){
      case UiRadioPhase::Scanning:return tr("Scanning...","Suche läuft...","Wyszukiwanie...");
      case UiRadioPhase::Connecting:return tr("Connecting...","Verbindung...","Łączenie...");
      case UiRadioPhase::Error:return tr("Failed - retry","Fehler - erneut versuchen","Błąd - ponów próbę");
      case UiRadioPhase::Ready:return tr("Select from list","Aus Liste wählen","Wybierz z listy");
      default:return tr("Disconnected","Nicht verbunden","Rozłączono");
    }
}
const char* monitor_text(){
    if(demo_enabled)return "DEMO";

    if(!last_telemetry.connected)return tr("Offline","Offline","Rozłączono");
    if(!last_telemetry.valid_mask)return tr("Waiting for data","Warte auf Daten","Brak bieżących danych");
    if(last_telemetry.extended_live){
        if(!bleState.basic)return tr("LIVE · no A0","LIVE · A0 fehlt","LIVE · brak A0");
        if(!bleState.config)return tr("LIVE · no AB01","LIVE · AB01 fehlt","LIVE · brak AB01");
        return tr("Extended LIVE","Erweitert LIVE","Pełne LIVE");
    }
    if(bleState.monitor_state==1)return tr("Reading extended data","Erweiterte Daten laden","Odczyt danych rozszerz.");
    return tr("Basic LIVE","Basis-LIVE","Podstawowe LIVE");
}
const char* setting_name(unsigned i){
    switch(i){
      case 0:return tr("Lights","Licht","Światła");
      case 1:return tr("Cruise enable","Tempomat","Tempomat");
      case 2:return tr("Riding mode","Fahrmodus","Tryb jazdy");
      case 3:return tr("Units","Einheiten","Jednostki");
      case 4:return tr("Kickstart / start mode","Kickstart / Startmodus","Kickstart / tryb startu");
      case 5:return tr("Speed limit 1","Tempolimit 1","Limit prędkości 1");
      case 6:return tr("Speed limit 2","Tempolimit 2","Limit prędkości 2");
      case restoreField:return tr("Restore limits","Limits wiederherstellen","Przywróć limity");
      case escField:return tr("ESC · global limit","ESC · Gesamtlimit","ESC · limit główny");
      default:return tr("Speed limit 3","Tempolimit 3","Limit prędkości 3");
    }
}
const char* setting_value(unsigned field,unsigned value){
    if(field==2)return value==0?"ECO":value==1?tr("NORMAL","NORMAL","NORMAL"):"SPORT";
    if(field==3)return value?"mph":"km/h";
    if(field==4)return value?"1":"0";
    if(field>=5){static char valueText[24];snprintf(valueText,sizeof(valueText),"%u km/h",value);return valueText;}
    return value?tr("ON","AN","WŁ"):tr("OFF","AUS","WYŁ");
}
const char* resultText(){
    using Result=air6_settings::Result;
    static char detail[110];
    switch(static_cast<Result>(bleState.setting_result)){
      case Result::RestoreMismatch:return tr("Limits differ from backup","Limits weichen von der Sicherung ab","Limity różnią się od kopii");
      case Result::Unknown:return tr("BLE lost · write outcome unknown","BLE getrennt · Ergebnis unbekannt","Utracono BLE · wynik zapisu nieznany");
      case Result::Rejected:return tr("Not sent · check connection and stop","Nicht gesendet · Verbindung und Halt prüfen","Nie wysłano · sprawdź połączenie i postój");
      case Result::Timeout:return tr("Change unconfirmed · check settings","Nicht bestätigt · Werte prüfen","Brak potwierdzenia · sprawdź ustawienia");
      case Result::Different:
        snprintf(detail,sizeof(detail),tr("%s · requested %u · read %u","%s · Soll %u · Ist %u","%s · żądano %u · odczyt %u"),
            bleState.last_field==4?"Kickstart":setting_name(bleState.last_field),unsigned(bleState.last_request),unsigned(bleState.last_read));
        if(bleState.last_field>=5)strncat(detail," km/h",sizeof(detail)-strlen(detail)-1);
        return detail;
      case Result::OtherChanged:return tr("Value matches · other fields differ","Wert stimmt · andere Felder abweichend","Wartość zgodna · różnią się inne pola");
      case Result::NoLive:return tr("No fresh LIVE after write","Keine neuen LIVE-Daten","Po zapisie brak nowych danych LIVE");
      case Result::NoConfig:return tr("No fresh config after write","Keine neue Konfiguration","Po zapisie brak nowej konfiguracji");
      case Result::EscTimeout:return tr("ESC · no valid reply","ESC · keine gültige Antwort","ESC · brak poprawnej odpowiedzi");
      default:return "";
    }
}
const char* blockText(){
    if(demo_enabled)return tr("Demo · no writes","Demo · kein Schreiben","Demo · zapis wyłączony");
    if(!bleState.connected)return tr("Connect BLE","BLE verbinden","Połącz BLE");
    if(bleState.block==WriteBlock::MissingA0)return tr("No fresh A0 · writes blocked","Kein aktuelles A0 · Schreiben gesperrt","Brak świeżej ramki A0 · zapis zablokowany");
    if(bleState.monitor_state==1)return tr("Starting LIVE automatically","LIVE startet automatisch","Uruchamianie LIVE");

    switch(bleState.block){
      case WriteBlock::Basic:return tr("A0 · waiting for a stable stop","A0 · warte auf sicheren Stillstand","A0 · czekam na potwierdzenie postoju");
      case WriteBlock::Standstill:return tr("F1 · wait at rest for stable readings","F1 · im Stillstand auf stabile Werte warten","F1 · poczekaj na stabilne odczyty na postoju");
      case WriteBlock::Live:return tr("No AB00 · Bluetooth > Retry LIVE","AB00 fehlt · Bluetooth > LIVE erneut","Brak AB00 · Bluetooth > Ponów LIVE");
      case WriteBlock::Config:return tr("No AB01 · Bluetooth > Retry LIVE","AB01 fehlt · Bluetooth > LIVE erneut","Brak AB01 · Bluetooth > Ponów LIVE");
      case WriteBlock::Motion:return tr("Motion detected","Bewegung erkannt","Wykryto ruch");
      case WriteBlock::Mode:return tr("Select Normal or Sport in Vehicle","Im Fahrzeug Normal oder Sport wählen","Wybierz Normal lub Sport w menu Pojazd");
      case WriteBlock::Conflict:return tr("Mode flags disagree","Modusdaten widersprüchlich","Niezgodne dane trybu");
      case WriteBlock::Pending:return tr("Waiting for response","Warte auf Antwort","Oczekiwanie na odpowiedź");

      case WriteBlock::Profile:return tr("Unknown controller profile","Unbekanntes Steuerprofil","Nieznany profil sterownika");
      default:return tr("Waiting for BLE monitor","Warte auf BLE-Monitor","Oczekiwanie na monitor BLE");
    }
}
bool canDraft(){
    return !demo_enabled&&bleState.connected&&bleState.setting_result!=1&&
        last_telemetry.extended_live&&last_telemetry.configuration_valid&&
        !last_telemetry.motion_detected&&can_network;
}
bool ecoChoice(){return reviewMode==0&&desired_field>=1&&desired_field<=3;}
bool needsBackup(unsigned field){
    return (field>=5&&field<=7)||field==restoreField;
}
bool restoreAvailable(){
    return canDraft()&&bleState.initial_limits&&
        bleState.initial_limits!=limit_backup::pack(last_telemetry.config_limits+1);
}
bool fieldReady(unsigned field){
    if(needsBackup(field)&&!bleState.initial_limits)return false;
    if(field==restoreField&&(!restoreAvailable()||bleState.initial_limits!=reviewInitial))return false;
    if(!bleState.basic||!bleState.control_ready||demo_enabled||last_telemetry.motion_detected||!can_network)return false;
    if(field<=3)return true;
    return bleState.advanced_ready;
}
bool confirmReady(){
    return fieldReady(desired_field)&&(reviewMode==last_telemetry.mode)&&
           (!ecoChoice()||lampChoice!=0);
}
lv_obj_t* sendButton=nullptr;
lv_obj_t* sendStatus=nullptr;

lv_obj_t* bootButtons[2]{};
void updateReview(){
    if(!sendButton||!sendStatus)return;
    const bool ready=confirmReady();
    enabled(sendButton,ready);
    for(unsigned i=0;i<2;++i)if(lampChoices[i])select_btn(lampChoices[i],lampChoice==i+1);
    const char* message=ready?tr("Wait for a new controller response.","Neue Steuergeräteantwort abwarten.","Poczekaj na nową odpowiedź sterownika."):blockText();
    if(ready&&desired_field==escField)message=tr("One ESC request · effect unverified","Ein ESC-Befehl · Wirkung ungeprüft","Jedna próba zapisu ESC · efekt niepotwierdzony");
    if(bleState.advanced_ready&&needsBackup(desired_field)&&!bleState.initial_limits)
        message=tr("No verified limit backup","Keine geprüfte Sicherung","Brak sprawdzonej kopii limitów");
    if(ecoChoice()&&!lampChoice)message=tr("Select the light setting to send.","Lichtzustand auswählen.","Wybierz stan świateł do wysłania.");
    set_label(sendStatus,message,ready?MUTED:orange);
}
void reviewLamp(lv_event_t* e){
    lampChoice=uint8_t(intptr_t(lv_event_get_user_data(e)));updateReview();
}
void vehicle_pick(lv_event_t* e){
    if(!can_network||!bleState.control_ready||demo_enabled||last_telemetry.motion_detected)return;
    const unsigned packed=static_cast<unsigned>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    if(!fieldReady(packed>>4))return;
    desired_field=packed>>4;desired_value=packed&15;confirm_from=NetPage::Menu;
    reviewMode=last_telemetry.mode;
    lampChoice=ecoChoice()?bleState.lamp_hint:0;
    open_net(NetPage::VehicleConfirm);
}
void reviewRestore(lv_event_t*){
    if(!restoreAvailable())return;
    desired_field=restoreField;desired_value=0;
    reviewInitial=bleState.initial_limits;
    reviewMode=last_telemetry.mode;confirm_from=NetPage::Advanced;
    open_net(NetPage::VehicleConfirm);
}
void vehicle_commit(lv_event_t*){
    if(!confirmReady())return;
    UiNetAction a{};a.kind=UiNetKind::VehicleSetting;a.setting_field=desired_field;a.setting_value=desired_value;
    if(desired_field==restoreField)a.initial_limits=reviewInitial;
    a.session=bleState.session;a.source_imperial=last_telemetry.imperial;a.source_mode=uint8_t(last_telemetry.mode);a.lamp_choice=ecoChoice()?lampChoice:0;
    if(queue_net(a)){bleState.control_ready=false;bleState.advanced_ready=false;bleState.setting_result=1;open_net(confirm_from);}
}
void refresh_vehicle(){
    const auto& t=last_telemetry;
    const uint32_t bits[]={T_HEADLIGHT,T_CRUISE,T_MODE,T_UNITS};
    const int vals[]={int(t.headlight),int(t.cruise_enabled),t.mode,int(t.imperial)};
    for(unsigned i=0;i<4;i++){
      const bool valid=(t.valid_mask&bits[i])&&vals[i]>=0;
      bool flash=i==0&&t.lamp_pulsing;
      const char* state=flash?tr("Flashing","Blinkt","Miga"):valid?setting_value(i,vals[i]):"--";
      if(vehicle_values[i])set_label(vehicle_values[i],state,flash?orange:palette.ice);
      for(unsigned j=0;j<(i==2?3u:2u);j++)if(vehicle_buttons[i][j]){
          const bool active=!flash&&valid&&j==unsigned(vals[i]);
          select_btn(vehicle_buttons[i][j],active);
      }
    }
}
void refresh_advanced(){
    const auto& t=last_telemetry;
    for(unsigned i=0;i<3;i++){
        char value[20]="--";if(t.configuration_valid){
            const unsigned v=t.config_limits[i+1];
            if(t.imperial){
                const unsigned m=air6_settings::mph10(v);
                snprintf(value,sizeof(value),"%u.%u",m/10,m%10);
            }else snprintf(value,sizeof(value),"%u",v);
        }
        if(advanced_values[i])set_label(advanced_values[i],value,TEXT);
    }
    for(int j=0;j<2;++j)if(bootButtons[j])select_btn(bootButtons[j],t.extended_live&&int(t.boot_flag)==j);
    if(advanced_values[3])set_label(advanced_values[3],t.extended_live?(t.boot_flag?"1":"0"):"--",palette.ice);
}
void boot_pick(lv_event_t* e){
    if(!canDraft())return;
    desired_field=uint8_t(air6_settings::Field::BootMode);
    desired_value=uint8_t(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    reviewMode=last_telemetry.mode;confirm_from=NetPage::Advanced;open_net(NetPage::VehicleConfirm);
}
void edit_limit(lv_event_t* e){
    if(!canDraft())return;
    limit_index=uint8_t(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    if(limit_index<=escIndex)open_net(NetPage::LimitEditor);
}
void limit_key(lv_event_t* e){
    if(!limitField)return;
    set_label(limitError,last_telemetry.imperial?"mph":"km/h",MUTED);
    const int key=int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    if(key==12&&last_telemetry.imperial){
        const char* text=lv_textarea_get_text(limitField);
        if(!strchr(text,'.'))lv_textarea_add_text(limitField,*text?".":"0.");
        return;
    }
    if(key==10){lv_textarea_set_text(limitField,"");return;}
    if(key==11){lv_textarea_delete_char(limitField);return;}
    if(key>=0&&key<=9){char str[2]={char('0'+key),0};lv_textarea_add_text(limitField,str);}
}
void limit_review(lv_event_t*){
    if(!limitField||!canDraft())return;
    const char* text=lv_textarea_get_text(limitField);
    uint8_t value=0;
    const bool esc=limit_index==escIndex;
    if(!air6_settings::parseLimit(text,last_telemetry.imperial,esc,value)){
        const char* error=esc?tr("Enter 1–60","1–60 eingeben","Wpisz 1–60"):tr("Enter 1–255","1–255 eingeben","Wpisz 1–255");
        if(last_telemetry.imperial)error=esc?"0.6–37.3 mph":"0.6–158.4 mph";
        set_label(limitError,error,0xF6AF6D);return;
    }
    if(last_telemetry.imperial)snprintf(mphRequest,sizeof(mphRequest),"%.5s",text);
    desired_field=uint8_t(air6_settings::Field::Limit1)+limit_index;desired_value=uint8_t(value);
    reviewMode=last_telemetry.mode;confirm_from=NetPage::Advanced;open_net(NetPage::VehicleConfirm);
}
void refresh_configuration(){
    const auto& t=last_telemetry;
    for(unsigned i=0;i<4;i++){char v[16]="--";if(t.configuration_valid)snprintf(v,sizeof(v),"%u",unsigned(t.config_limits[i]));if(config_values[i])set_label(config_values[i],v,TEXT);}
    const bool flags[]={t.boot_flag,t.lock_flag,t.ambient_flag};
    for(unsigned i=0;i<3;i++)if(config_values[i+4])set_label(config_values[i+4],t.extended_live?(flags[i]?"1":"0"):"--",TEXT);
}

void refresh_trace(){
    if(!bleTrace)return;
    char line[52],word[8]="----";
    if(last_telemetry.extended_live)snprintf(word,sizeof(word),"%04X",unsigned(last_telemetry.live_word));
    snprintf(line,sizeof(line),tr("Session %lu · F1 %s","Sitzung %lu · F1 %s","Sesja %lu · F1 %s"),
        (unsigned long)bleState.session,word);
    set_label(bleTrace,line,cyan);
}
#include "velocity_pages.inc"
void render_net(){
    if(net){if(passwordInput)lv_textarea_set_text(passwordInput,"");lv_obj_delete(net);}
    batteryTile=nullptr;menuTime=nullptr;ssidInput=passwordInput=keyboard=formError=nullptr;limitField=limitError=bleTrace=nullptr;
    bootButtons[0]=bootButtons[1]=sendButton=sendStatus=nullptr;
    memset(advanced_values,0,sizeof(advanced_values));memset(detail_values,0,sizeof(detail_values));memset(vehicle_values,0,sizeof(vehicle_values));detail_status=nullptr;memset(vehicle_buttons,0,sizeof(vehicle_buttons));memset(lampChoices,0,sizeof(lampChoices));memset(config_values,0,sizeof(config_values));memset(choices,0,sizeof(choices));
    net=panel(u.root,0,0,480,320);lv_obj_set_style_bg_color(net,lv_color_hex(BG),0);lv_obj_set_style_bg_opa(net,LV_OPA_COVER,0);lv_obj_add_flag(net,LV_OBJ_FLAG_CLICKABLE);
    const char* title=netPage==NetPage::Advanced?tr("ADVANCED","ERWEITERT","ZAAWANSOWANE"):netPage==NetPage::LimitEditor?tr("SPEED LIMIT","TEMPOLIMIT","LIMIT PRĘDKOŚCI"):netPage==NetPage::Ble?tr("BLUETOOTH / BLE","BLUETOOTH / BLE","BLUETOOTH / BLE"):netPage==NetPage::Wifi?tr("OTA / WI-FI","OTA / WLAN","OTA / WI-FI"):netPage==NetPage::WifiForm?tr("CONNECT WI-FI","WLAN VERBINDEN","POŁĄCZ WI-FI"):netPage==NetPage::Details?tr("LIVE DETAILS","LIVE-DATEN","DANE LIVE"):netPage==NetPage::Nfc?"NFC":netPage==NetPage::OtaConfirm?"OTA":tr("SETTINGS","EINSTELLUNGEN","USTAWIENIA");

    if(netPage==NetPage::Menu)title=tr("VEHICLE","FAHRZEUG","POJAZD");
    if(netPage==NetPage::VehicleInfo)title=tr("PARAMETERS","PARAMETER","PARAMETRY");
    if(netPage==NetPage::Appearance)title=tr("DISPLAY","DISPLAY","EKRAN");
    if(netPage==NetPage::VehicleConfirm)title=tr("CONFIRM","BESTÄTIGEN","POTWIERDŹ");
    if(netPage==NetPage::DeleteCard)title="NFC";
    if(netPage==NetPage::Ota)title="OTA";
    if(netPage==NetPage::Networks||netPage==NetPage::WifiForm||netPage==NetPage::Wifi)title="WI-FI";
    if(netPage==NetPage::Ble||netPage==NetPage::Peer)title="BLUETOOTH";
    if(netPage==NetPage::Details)title=tr("TELEMETRY","TELEMETRIE","TELEMETRIA");
    header(title);
    if(netPage==NetPage::Hub){hub();return;}
    if(netPage==NetPage::Ble){bluetooth();return;}
    if(netPage==NetPage::Peer){
        label(net,22,82,430,F16,MUTED,tr("Saved device","Gespeichertes Gerät","Zapisane urządzenie"));
        label(net,22,110,430,&dash_v22,TEXT,bleState.saved_addr);
        radio(12,164,456,58,bleState.reconnect?tr("Auto reconnect · ON","Automatik · AN","Łącz ponownie · WŁ"):tr("Auto reconnect · OFF","Automatik · AUS","Łącz ponownie · WYŁ"),UiNetKind::BleAuto,bleState.reconnect);
        radio(12,244,456,58,tr("Forget","Vergessen","Zapomnij"),UiNetKind::BleForget);return;
    }
    if(netPage==NetPage::Wifi||netPage==NetPage::Networks||netPage==NetPage::Ota){wireless();return;}
    if(netPage==NetPage::Nfc||netPage==NetPage::DeleteCard){cards();return;}
    if(netPage==NetPage::Appearance){displayPage();return;}
    if(netPage==NetPage::Details){details();return;}
    if(netPage==NetPage::Confirm){
      card_bg(8,63,464,89,true);
      label(net,22,78,436,F16,MUTED,tr("Speed is not confirmed.","Geschwindigkeit nicht bestätigt.","Prędkość niepotwierdzona."));
      label(net,22,108,436,F16,TEXT,tr("Use connections only while parked.","Verbindungen nur im Stand nutzen.","Połączenia zmieniaj tylko na postoju."));
      primary(action(net,18,164,444,62,tr("I am parked","Ich stehe","Jestem na postoju"),net_confirm));
      action(net,18,258,444,48,tr("Cancel","Abbrechen","Anuluj"),net_close);return;
    }
    if(netPage==NetPage::Menu){

      const char* status=tr("Connect BLE for vehicle controls","BLE für Fahrzeugsteuerung verbinden","Połącz BLE, aby sterować pojazdem");
      uint32_t statusColor=MUTED;
      if(demo_enabled)status=tr("Demo: controls disabled","Demo: Steuerung gesperrt","Demo: sterowanie nieaktywne");
      else if(bleState.setting_result==1)status=tr("Waiting for scooter confirmation","Warte auf Bestätigung","Oczekiwanie na potwierdzenie");
      else if(bleState.setting_result==2){status=tr("Change confirmed by scooter","Änderung bestätigt","Zmiana potwierdzona");statusColor=GREEN;}
      else if(bleState.setting_result>=3&&resultText()[0]){status=resultText();statusColor=0xF6AF6D;}
      else if(bleState.control_ready){
          status=tr("Parked - controls ready","Stillstand - Steuerung bereit","Postój - sterowanie gotowe");
          statusColor=GREEN;
      }
      if(!bleState.control_ready&&bleState.setting_result!=1&&(!resultText()[0]||bleState.block==WriteBlock::MissingA0)){status=blockText();statusColor=orange;}
      if(bleState.setting_result==13&&bleState.block==WriteBlock::MissingA0)status=tr("Write unknown · A0 missing, writes blocked","Ergebnis offen · A0 fehlt, gesperrt","Wynik nieznany · brak A0, zapis zablokowany");
      label(net,14,74,452,F12,statusColor,status);
      for(unsigned i=0;i<2;i++){
          int x=12+int(i)*230;
          card_bg(x,100,226,84);
          label(net,x+12,106,144,F16,TEXT,setting_name(i));
          vehicle_values[i]=label(net,x+152,107,62,F12,palette.ice,"--",LV_TEXT_ALIGN_RIGHT);
          for(int j=0;j<2;j++){
              auto* b=action(net,x+7+108*j,132,104,46,setting_value(i,j),vehicle_pick,
                            reinterpret_cast<void*>(intptr_t((i<<4)|j)),F16);
              vehicle_buttons[i][j]=b;
              enabled(b,fieldReady(i));
          }
      }
      card_bg(12,190,456,57);
      label(net,23,197,144,F12,MUTED,setting_name(2));
      vehicle_values[2]=label(net,23,213,144,F16,TEXT,"--");
      for(int j=0;j<3;j++){
          auto* b=action(net,180+j*93,196,88,44,setting_value(2,j),vehicle_pick,reinterpret_cast<void*>(intptr_t(32|j)),F12);
          vehicle_buttons[2][j]=b;
          if(!bleState.control_ready||demo_enabled){lv_obj_add_state(b,LV_STATE_DISABLED);lv_obj_set_style_opa(b,LV_OPA_50,LV_STATE_DISABLED);}
      }
      card_bg(12,254,265,54);
      label(net,23,261,74,F12,MUTED,setting_name(3));
      vehicle_values[3]=label(net,23,278,74,F16,TEXT,"--");
      for(int j=0;j<2;j++){
          auto* b=action(net,100+j*83,259,78,44,setting_value(3,j),vehicle_pick,reinterpret_cast<void*>(intptr_t(48|j)),F12);
          vehicle_buttons[3][j]=b;
          if(!fieldReady(3)){lv_obj_add_state(b,LV_STATE_DISABLED);lv_obj_set_style_opa(b,LV_OPA_50,LV_STATE_DISABLED);}
      }
      auto* advanced=action(net,284,254,184,54,tr("Advanced","Erweitert","Zaawansowane"),net_open,reinterpret_cast<void*>(static_cast<intptr_t>(NetPage::Advanced)),F16);
      primary(advanced);
      refresh_vehicle();return;
    }
    if(netPage==NetPage::Advanced){
      const bool ready=bleState.advanced_ready&&!demo_enabled;
      const char* status=ready?tr("Bench mode - write, then verify","Prüfstand - schreiben, dann prüfen","Postój - zapis i weryfikacja"):tr("Fresh LIVE required, Normal/Sport","Aktuelle LIVE-Daten, Normal/Sport","Wymagane aktualne LIVE, Normal/Sport");
      if(bleState.setting_result==1)status=tr("Waiting for controller","Warte auf Steuergerät","Oczekiwanie na sterownik");
      if(bleState.setting_result==2)status=tr("Confirmed by controller","Vom Steuergerät bestätigt","Potwierdzone przez sterownik");
      if(bleState.setting_result>=3)status=resultText();
      if(bleState.setting_result==5)status=tr("ESC reply matches · effect unverified","ESC-Antwort passt · Wirkung ungeprüft","Zgodna odpowiedź ESC · efekt niepotwierdzony");
      if(bleState.setting_result==6)status=tr("ESC returned a different value","ESC meldet anderen Wert","ESC zwrócił inną wartość");
      if(bleState.setting_result==7)status=tr("ESC error response","ESC-Fehlermeldung","Sterownik ESC zwrócił błąd");
      if(!ready&&(bleState.setting_result==0||bleState.block==WriteBlock::MissingA0))status=blockText();
      if(ready&&!bleState.initial_limits&&bleState.setting_result<3)
          status=tr("No verified limit backup","Keine geprüfte Sicherung","Brak sprawdzonej kopii limitów");
      if(bleState.setting_result==13&&bleState.block==WriteBlock::MissingA0)
          status=tr("Write unknown · A0 missing, writes blocked","Ergebnis offen · A0 fehlt, gesperrt","Wynik nieznany · brak A0, zapis zablokowany");
      label(net,14,58,452,F12,ready&&bleState.initial_limits&&bleState.setting_result<3?GREEN:orange,status);
      card_bg(12,76,456,62);
      label(net,22,82,235,F12,MUTED,tr("Kickstart / start mode","Kickstart / Startmodus","Kickstart / tryb startu"));
      advanced_values[3]=label(net,22,100,74,F22,TEXT,"--");
      label(net,85,105,145,F12,0xF6AF6D,tr("Polarity untested","Polarität ungeprüft","Znaczenie niepotw."));
      for(unsigned j=0;j<2;j++){auto* b=action(net,260+j*100,85,96,44,j?"1":"0",boot_pick,reinterpret_cast<void*>(intptr_t(j)),F16);bootButtons[j]=b;if(!canDraft()){lv_obj_add_state(b,LV_STATE_DISABLED);lv_obj_set_style_opa(b,LV_OPA_50,LV_STATE_DISABLED);}}
      label(net,14,149,452,F12,MUTED,last_telemetry.imperial?tr("Ride profiles · mph","Fahrprofile · mph","Profile jazdy · mph"):tr("Ride profiles · km/h","Fahrprofile · km/h","Profile jazdy · km/h"));
      for(unsigned i=0;i<3;i++){
          int x=12+i*154;
          card_bg(x,166,148,95);
          char titleText[30];snprintf(titleText,sizeof(titleText),"%s %u",tr("Limit","Limit","Limit"),i+1);
          label(net,x+8,170,132,F12,MUTED,titleText);
          advanced_values[i]=label(net,x+8,181,132,F28,TEXT,"--",LV_TEXT_ALIGN_CENTER);
          auto* b=action(net,x+5,214,138,44,tr("Edit value","Wert ändern","Zmień wartość"),edit_limit,reinterpret_cast<void*>(intptr_t(i)),F12);
          if(!canDraft()){lv_obj_add_state(b,LV_STATE_DISABLED);lv_obj_set_style_opa(b,LV_OPA_50,LV_STATE_DISABLED);}
      }

      auto* escButton=action(net,12,268,124,44,tr("ESC · limit","ESC · Limit","ESC · limit"),edit_limit,reinterpret_cast<void*>(intptr_t(escIndex)),F12);
      primary(escButton);enabled(escButton,canDraft());
      auto* restore=action(net,143,268,167,44,tr("Restore limits","Limits zurück","Przywróć limity"),reviewRestore,nullptr,F12);
      enabled(restore,restoreAvailable());
      action(net,317,268,151,44,tr("Raw parameters","Rohparameter","Surowe parametry"),net_open,reinterpret_cast<void*>(static_cast<intptr_t>(NetPage::VehicleInfo)),F12);
      refresh_advanced();return;
    }
    if(netPage==NetPage::LimitEditor){
      const bool esc=limit_index==escIndex;
      char info[48];snprintf(info,sizeof(info),"%s %u",tr("Mode","Modus","Tryb"),limit_index+1);
      card_bg(12,62,183,143);
      label(net,24,65,159,F16,MUTED,esc?tr("ESC limit","ESC-Limit","Limit ESC"):info);
      const bool miles=last_telemetry.imperial;
      char current[30]={},original[16]={};
      if(!esc){
          const unsigned value=last_telemetry.config_limits[limit_index+1];
          if(miles){
              const unsigned m=air6_settings::mph10(value);
              snprintf(original,sizeof(original),"%u.%u",m/10,m%10);
          }else snprintf(original,sizeof(original),"%u",value);
          snprintf(current,sizeof(current),"%s %s",original,miles?"mph":"km/h");
      }
      label(net,24,85,159,F12,MUTED,esc?tr("Current limit unknown","Istwert unbekannt","Bieżący limit nieznany"):tr("Current value","Aktueller Wert","Obecna wartość"));
      label(net,24,101,159,FH20,TEXT,esc?(miles?"-- mph":"-- km/h"):current);
      limitField=input_field(23,130,miles?112:161,50,original,false);
      if(miles)action(net,139,130,45,50,".",limit_key,reinterpret_cast<void*>(intptr_t(12)),F22);
      lv_textarea_set_accepted_chars(limitField,miles?"0123456789.":"0123456789");
      lv_textarea_set_max_length(limitField,miles?5:3);
      lv_obj_set_style_text_font(limitField,F28,0);lv_textarea_set_cursor_pos(limitField,LV_TEXTAREA_CURSOR_LAST);
      limitError=label(net,24,183,159,F12,MUTED,miles?"mph":esc?"km/h":tr("km/h · experimental","km/h · experimentell","km/h · testowe"));
      const int keys[]={1,2,3,4,5,6,7,8,9,10,0,11};
      for(int i=0;i<12;i++){
          char digit[2]={char('0'+keys[i]),0};
          const char* caption=keys[i]==10?tr("Clear","Löschen","Wyczyść"):keys[i]==11?"DEL":digit;
          action(net,205+(i%3)*89,62+(i/3)*64,84,57,caption,limit_key,reinterpret_cast<void*>(intptr_t(keys[i])),keys[i]>=10?F12:F22);
      }
      primary(action(net,12,211,183,48,tr("Review","Prüfen","Sprawdź"),limit_review));
      action(net,12,266,183,45,tr("Cancel","Abbrechen","Anuluj"),net_back,nullptr,F12);
      return;
    }
    if(netPage==NetPage::VehicleInfo){
      card_bg(8,76,464,191,true);
      label(net,14,59,452,F12,palette.ice,tr("Controller configuration - read only","Steuergerät - nur lesen","Konfiguracja sterownika - odczyt"));
      const char* names[]={tr("Cruise limit byte","Tempomat-Limitwert","Limit tempomatu"),tr("Mode 1 limit byte","Modus 1 Limitwert","Limit trybu 1"),tr("Mode 2 limit byte","Modus 2 Limitwert","Limit trybu 2"),tr("Mode 3 limit byte","Modus 3 Limitwert","Limit trybu 3"),tr("Start mode flag","Startmodus-Flag","Flaga trybu startu"),tr("Lock flag","Sperr-Flag","Flaga blokady"),tr("Ambient light flag","Ambientelicht-Flag","Flaga podświetlenia")};
      for(unsigned i=0;i<7;i++){
        int y=84+int(i)*24;
        label(net,22,y+3,315,F12,MUTED,names[i]);
        config_values[i]=label(net,354,y+3,102,F12,TEXT,"--",LV_TEXT_ALIGN_RIGHT);
      }
      label(net,14,277,452,F12,MUTED,tr("Raw values; lock/start behavior not validated.","Rohwerte; Sperre/Start nicht verifiziert.","Surowe dane; blokada/start niepotwierdzone."));

      refresh_configuration();return;
    }
    if(netPage==NetPage::VehicleConfirm){
      auto* c=card_bg(12,62,456,138);
      label(c,13,12,430,F16,MUTED,setting_name(desired_field));
      if(desired_field==restoreField){
          uint8_t first[3]{};
          limit_backup::unpack(reviewInitial,first);
          for(int i=0;i<2;++i){
              const auto* v=i?first:last_telemetry.config_limits+1;
              char text[48];
              snprintf(text,sizeof(text),"%u / %u / %u km/h",unsigned(v[0]),unsigned(v[1]),unsigned(v[2]));
              label(c,13,47+i*43,182,F16,MUTED,i?tr("First reading","Erste Messung","Pierwszy odczyt"):tr("Current","Aktuell","Obecnie"));
              label(c,187,44+i*43,252,&dash_v22,i?orange:TEXT,text,LV_TEXT_ALIGN_RIGHT);
          }
      }else{
          label(c,13,48,148,F12,MUTED,tr("Requested value","Neuer Wert","Nowa wartość"));
          label(c,13,70,430,&dash_v22,orange,setting_value(desired_field,desired_value));
          if(desired_field>=5&&last_telemetry.imperial){
              char note[96];
              snprintf(note,sizeof(note),tr("%s mph · rounded to whole km/h","%s mph · auf ganze km/h gerundet","%s mph · po zaokrągleniu do pełnych km/h"),mphRequest);
              label(c,13,104,424,F12,cyan,note);
          }
          if(desired_field==escField){
              label(c,213,50,228,F12,MUTED,tr("Separate from profiles 1–3","Getrennt von Profil 1–3","Osobno od profili 1–3"),LV_TEXT_ALIGN_RIGHT);
              label(c,213,76,228,F16,TEXT,tr("Current limit unknown","Istwert unbekannt","Bieżący limit nieznany"),LV_TEXT_ALIGN_RIGHT);
          }else if(desired_field>=5){
              char old[24];snprintf(old,sizeof(old),"%u km/h",unsigned(last_telemetry.config_limits[desired_field-4]));
              label(c,268,22,176,F12,MUTED,tr("Controller value","Steuergerät","W sterowniku"),LV_TEXT_ALIGN_RIGHT);
              label(c,268,42,176,FH20,TEXT,old,LV_TEXT_ALIGN_RIGHT);
          }
          if(desired_field==4){
              label(c,231,20,212,F12,MUTED,tr("Start flag · current","Startbit · aktuell","Bit startu · teraz"),LV_TEXT_ALIGN_RIGHT);
              label(c,306,39,137,FH20,TEXT,last_telemetry.boot_flag?"1":"0",LV_TEXT_ALIGN_RIGHT);
          }
      }
      if(ecoChoice()){
          label(c,221,16,222,F16,TEXT,tr("Lights · ECO","Licht · ECO","Światła · ECO"));
          label(c,221,42,222,F12,MUTED,tr("Included in this change","Wird mitgesendet","Stan wysyłany z poleceniem"));
          for(int i=0;i<2;++i)
              lampChoices[i]=action(c,221+i*110,70,102,48,setting_value(0,i),reviewLamp,
                                    reinterpret_cast<void*>(intptr_t(i+1)),F16);
      }
      label(net,14,205,452,F12,MUTED,desired_field>=4?tr("Experimental write. Parked only. No throttle.","Testschreibzugriff. Stillstand. Kein Gas.","Zapis testowy. Postój. Nie naciskaj gazu."):tr("Confirm only at a standstill. No throttle.","Nur im Stand bestätigen. Kein Gas.","Zatwierdź tylko na postoju. Nie naciskaj gazu."));
      sendStatus=label(net,14,226,452,F12,MUTED,"");
      action(net,14,264,180,44,tr("Cancel","Abbrechen","Anuluj"),net_back);
      sendButton=action(net,204,264,262,44,tr("Confirm","Bestätigen","Potwierdź"),vehicle_commit);
      primary(sendButton);updateReview();
      return;
    }
    if(netPage==NetPage::WifiForm){
      primary(action(net,342,5,129,44,tr("Connect","Verbinden","Połącz"),wifi_submit));
      label(net,14,75,80,F12,MUTED,"SSID");ssidInput=input_field(95,61,370,42,formSsid,false);
      label(net,14,118,80,F12,MUTED,tr("Password","Passwort","Hasło"));passwordInput=input_field(95,106,370,42,"",true);
      formError=label(net,14,149,452,F12,MUTED,tr("Password not saved after restart","Passwort nach Neustart nicht gespeichert","Hasło nie jest zapisywane po restarcie"));
      keyboard=lv_keyboard_create(net);lv_obj_set_align(keyboard,LV_ALIGN_TOP_LEFT);lv_obj_set_pos(keyboard,0,165);lv_obj_set_size(keyboard,480,155);lv_obj_set_style_bg_color(keyboard,lv_color_hex(BG),LV_PART_MAIN);lv_obj_set_style_bg_color(keyboard,lv_color_hex(SURFACE_HIGH),LV_PART_ITEMS);lv_obj_set_style_text_color(keyboard,lv_color_hex(TEXT),LV_PART_ITEMS);lv_obj_set_style_border_color(keyboard,lv_color_hex(silver),LV_PART_ITEMS);lv_obj_set_style_bg_color(keyboard,lv_color_hex(orange),LV_PART_ITEMS|LV_STATE_PRESSED);lv_obj_set_style_radius(keyboard,2,LV_PART_ITEMS);lv_obj_set_style_bg_color(keyboard,lv_color_hex(0x824008),LV_PART_ITEMS|LV_STATE_CHECKED);lv_obj_set_style_text_color(keyboard,lv_color_hex(TEXT),LV_PART_ITEMS|LV_STATE_CHECKED);lv_obj_add_event_cb(keyboard,wifi_submit,LV_EVENT_READY,nullptr);lv_obj_add_event_cb(keyboard,net_back,LV_EVENT_CANCEL,nullptr);lv_keyboard_set_textarea(keyboard,formSsid[0]?passwordInput:ssidInput);return;
    }
    if(netPage==NetPage::OtaConfirm){
      card_bg(8,64,464,98,true);
      label(net,23,80,434,&dash_v16,TEXT,tr("Parked with stable power?","Stillstand und stabile Versorgung?","Postój i stabilne zasilanie?"));
      label(net,23,116,434,F12,MUTED,tr("Install signed update; do not remove power.","Signiertes Update; Strom nicht trennen.","Instalacja podpisanej wersji. Nie odłączaj zasilania."));
      radio(14,179,452,61,tr("Install on bench","Im Stand installieren","Instaluj na postoju"),UiNetKind::OtaInstall,true);
    return;
    }
}
void choose(lv_event_t* e){
    int i=static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    if(i<4)draft.theme=static_cast<KineticTheme>(i);else draft.language=static_cast<UiLanguage>(i-4);
    refresh_choice_styles();
}
void settings_apply(lv_event_t*){
    if(can_network&&!last_telemetry.motion_detected)pending=true;
    close_net();
}
void open_settings(lv_event_t*){
    if(net||!can_network)return;
    if(need_net_ack){open_net(NetPage::Confirm);return;}
    netAck=true;open_net(NetPage::Hub);
}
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
    set_label(u.clock,buf);if(menuTime)set_label(menuTime,buf,cyan);
}

#include "velocity_dash.inc"
}

void ui_init() {
    lv_obj_t* screen=lv_screen_active();
    if(u.root) lv_obj_delete(u.root);
    settings=nullptr;net=nullptr;menuTime=nullptr;netPage=NetPage::None;netAck=false;ssidInput=passwordInput=keyboard=formError=nullptr;u=Ui{};for(auto& i:icons)i=Icon{};
    lv_obj_set_style_bg_color(screen,lv_color_hex(BG),LV_PART_MAIN);
    lv_obj_set_style_bg_opa(screen,LV_OPA_COVER,LV_PART_MAIN);
    lv_obj_remove_flag(screen,LV_OBJ_FLAG_SCROLLABLE);
    u.root=panel(screen,0,0,480,320);
    lv_obj_set_style_bg_color(u.root,lv_color_hex(BG),LV_PART_MAIN);
    lv_obj_set_style_bg_opa(u.root,LV_OPA_COVER,LV_PART_MAIN);
    u.background=panel(u.root,0,0,480,320);
    if(velocity()){velocity_init();clock_update();return;}
    lv_obj_add_event_cb(u.background,backdrop,LV_EVENT_DRAW_MAIN,nullptr);
    u.clock=label(u.root,14,10,75,F16,UNAVAILABLE,"--:--");
    u.mode=label(u.root,168,10,133,F16,demo_enabled?0xF6AF6D:UNAVAILABLE,demo_enabled?"DEMO":tr("OFFLINE","OFFLINE","OFFLINE"),LV_TEXT_ALIGN_CENTER);
    u.cruise=label(u.root,122,12,44,F12,UNAVAILABLE,"CC --",LV_TEXT_ALIGN_CENTER);
    create_icon(Left,u.root,94,9,26,21); create_icon(Right,u.root,355,9,26,21);
    create_icon(Ble,u.root,402,7,17,24); create_icon(Lamp,u.root,440,8,30,22);
    action(u.root,306,2,39,32,LV_SYMBOL_SETTINGS,open_settings,nullptr, &lv_font_montserrat_22);
    const char* batt=tr("BATTERY","AKKU","AKUMULATOR");
    const char* motor=tr("POWER","LEISTUNG","MOC");
    const char* speed=tr("SPEED","TEMPO","PRĘDKOŚĆ");
    const char* range=tr("RANGE","REICHWEITE","ZASIĘG");
    if(apex()){
        create_gauge(speedGauge,5,u.root,9,44,240,181);
        label(u.root,57,75,144,F12,MUTED,speed,LV_TEXT_ALIGN_CENTER);
        u.speed=label(u.root,19,91,220,&dash_speed_84,UNAVAILABLE,"--",LV_TEXT_ALIGN_CENTER);
        u.speed_unit=label(u.root,25,179,210,F16,MUTED,"km/h",LV_TEXT_ALIGN_CENTER);
        label(u.root,32,229,100,F12,MUTED,range);
        u.range=label(u.root,137,226,91,F18,UNAVAILABLE,"-- km",LV_TEXT_ALIGN_RIGHT);
        u.battery_label=label(u.root,282,54,170,F12,MUTED,batt);
        u.battery=label(u.root,280,71,126,&lv_font_montserrat_32,UNAVAILABLE,"--%");
        create_icon(Battery,u.root,431,72,29,15);
        u.volts=label(u.root,280,109,175,F18,UNAVAILABLE,"-- V");
        create_gauge(batteryGauge,3,u.root,281,134,170,8);
        label(u.root,282,166,170,F12,MUTED,motor);
        u.power=label(u.root,279,182,179,&lv_font_montserrat_32,UNAVAILABLE,"-- W");
        u.amps=label(u.root,281,219,173,F18,UNAVAILABLE,"-- A");
        create_gauge(motorGauge,4,u.root,281,248,170,8);
    } else {
        u.battery_label=label(u.root,30,84,120,F12,MUTED,batt);
        u.battery=label(u.root,25,100,100,&lv_font_montserrat_32,UNAVAILABLE,"--%");
        create_icon(Battery,u.root,115,113,29,15);
        label(u.root,345,84,110,F12,MUTED,motor,LV_TEXT_ALIGN_RIGHT);
        u.power=label(u.root,325,101,135,F28,UNAVAILABLE,"-- W",LV_TEXT_ALIGN_RIGHT);
        create_gauge(speedGauge,2,u.root,160,91,160,10);
        label(u.root,153,102,19,F12,UNAVAILABLE,"0");
        u.scale_max=label(u.root,302,102,25,F12,UNAVAILABLE,"40",LV_TEXT_ALIGN_RIGHT);
        label(u.root,165,113,150,F12,MUTED,speed,LV_TEXT_ALIGN_CENTER);
        u.speed=label(u.root,160,124,160,&dash_speed_84,UNAVAILABLE,"--",LV_TEXT_ALIGN_CENTER);
        u.speed_unit=label(u.root,167,210,146,F16,MUTED,"km/h",LV_TEXT_ALIGN_CENTER);
        create_gauge(batteryGauge,0,u.root,20,145,78,70);
        create_gauge(motorGauge,1,u.root,382,145,78,70);
        label(u.root,107,144,31,F12,UNAVAILABLE,"100");
        label(u.root,107,207,31,F12,UNAVAILABLE,"0");
        label(u.root,340,144,40,F12,UNAVAILABLE,"1.2kW",LV_TEXT_ALIGN_RIGHT);
        label(u.root,343,207,37,F12,UNAVAILABLE,"0",LV_TEXT_ALIGN_RIGHT);
        u.volts=label(u.root,30,220,112,F22,UNAVAILABLE,"-- V",LV_TEXT_ALIGN_CENTER);
        u.amps=label(u.root,338,220,112,F22,UNAVAILABLE,"-- A",LV_TEXT_ALIGN_CENTER);
        label(u.root,162,239,80,F12,MUTED,range);
        u.range=label(u.root,240,235,74,F16,UNAVAILABLE,"-- km",LV_TEXT_ALIGN_RIGHT);
    }
    label(u.root,16,277,100,F12,MUTED,tr("TRIP","STRECKE","TRASA"));
    label(u.root,130,277,105,F12,MUTED,tr("ODO","GESAMT","PRZEBIEG"));
    label(u.root,250,277,105,F12,MUTED,tr("AVG","MITTEL","ŚREDNIA"));
    label(u.root,370,277,80,F12,MUTED,"TEMP");
    u.trip=label(u.root,16,294,94,F18,UNAVAILABLE,"-- km");
    u.odo=label(u.root,130,294,103,F18,UNAVAILABLE,"-- km");
    u.avg=label(u.root,250,294,110,F18,UNAVAILABLE,"-- km/h");
    u.temp=label(u.root,370,294,80,F18,UNAVAILABLE,"--\xC2\xB0" "C");
    create_icon(Temp,u.root,453,283,14,25);
    clock_update();
}
static void fit(lv_obj_t* l,const lv_font_t* font,int width){
    auto* text=lv_label_get_text(l);
    if(lv_text_get_width(text,strlen(text),font,0)>width)font=&dash_v16;
    if(lv_text_get_width(text,strlen(text),font,0)>width)font=F12;
    if(lv_obj_get_style_text_font(l,0)!=font)lv_obj_set_style_text_font(l,font,0);
}
void ui_update(const Telemetry& t) {
    if(netPage==NetPage::Details&&batteryTile&&(t.battery_pct!=last_telemetry.battery_pct||((t.valid_mask^last_telemetry.valid_mask)&T_BATTERY)))lv_obj_invalidate(batteryTile);
    const bool draftChanged=t.configuration_valid!=last_telemetry.configuration_valid||t.extended_live!=last_telemetry.extended_live||t.imperial!=last_telemetry.imperial;
    const bool changedConfig=t.config_flags!=last_telemetry.config_flags||t.boot_flag!=last_telemetry.boot_flag||memcmp(t.config_limits,last_telemetry.config_limits,4);
    bool changedStream=t.connected!=last_telemetry.connected||t.extended_live!=last_telemetry.extended_live||bool(t.valid_mask)!=bool(last_telemetry.valid_mask);
    const bool modeChanged=t.mode!=last_telemetry.mode;
    last_telemetry=t;
    if(changedStream&&netPage==NetPage::Ble)render_net();
    if(netPage==NetPage::Ble)refresh_trace();
    if(!u.root) return;
    const bool speedTrusted=(t.valid_mask&T_SPEED)!=0&&(!t.speed_provisional||(t.speed_kmh==0&&!t.motion_detected));
    can_settings=ui_settings_allowed(demo_enabled,t.connected,speedTrusted,t.speed_kmh);
    can_network=ui_network_allowed(demo_enabled,t.connected,speedTrusted,t.speed_kmh);
    need_net_ack=ui_network_confirm_required(demo_enabled,t.connected,speedTrusted);
    // Provisional speed must never authorize settings. Any nonzero raw motion
    // also closes connection menus, including when the display rounds to 0.
    if(!demo_enabled&&t.connected&&t.motion_detected){
        can_settings=false;can_network=false;need_net_ack=false;
    }
    if(!can_settings && settings)close_settings();
    if(!can_network&&net){close_net();memset(&nextNet,0,sizeof(nextNet));if(nfcState.armed)nextNet.kind=UiNetKind::NfcCancel;}
    if(netPage==NetPage::Advanced&&draftChanged)render_net();
    if((netPage==NetPage::LimitEditor||(netPage==NetPage::VehicleConfirm&&desired_field>=4))&&
        (draftChanged||changedConfig||modeChanged))open_net(NetPage::Advanced);
    if(netPage==NetPage::VehicleConfirm&&desired_field<4&&modeChanged)open_net(NetPage::Menu);
    if(netPage==NetPage::Menu){if(modeChanged)render_net();else refresh_vehicle();}
    if(netPage==NetPage::VehicleInfo)refresh_configuration();
    if(netPage==NetPage::Advanced)refresh_advanced();
    const bool imperial=(t.valid_mask&T_UNITS)&&t.imperial&&!demo_enabled;
    if(netPage==NetPage::Details){
        const float values[]={t.battery_pct,t.voltage_v,t.current_a,t.power_w,t.temp_c,t.motor_temp_c,t.trip_km,t.odo_km,t.speed_kmh};
        const TelemetryBit bits[]={T_BATTERY,T_VOLTAGE,T_CURRENT,T_POWER,T_TEMP,T_MOTOR_TEMP,T_TRIP,T_ODO,T_SPEED};
        const char* formats[]={"%.0f%%","%.1f V","%.1f A","%.1f W","%.0f °C","%.0f °C",imperial?"%.1f mi":"%.1f km",imperial?"%.1f mi":"%.1f km",imperial?"%.0f mph":"%.0f km/h"};
        for(unsigned i=0;i<9;i++){
          char value[35]="--";const bool valid=available(t,bits[i],values[i]);
          const bool provisional=!demo_enabled&&((i==0&&t.battery_provisional)||(i==1&&t.voltage_provisional)||(i==8&&t.speed_provisional));
          if(valid){snprintf(value,sizeof(value),formats[i],values[i]);if(provisional&&strlen(value)<sizeof(value)-2)strcat(value,"*");}
          set_label(detail_values[i],value,valid?(provisional?0xF6AF6D:TEXT):UNAVAILABLE);
        }
        for(int i=0;i<8;i++)fit(detail_values[i],&dash_v22,93);
        set_label(detail_status,monitor_text(),cyan);
        set_label(detail_values[9],(t.valid_mask&T_CRUISE)?setting_value(1,t.cruise_enabled):"--",TEXT);
    }
    const bool speed=available(t,T_SPEED,t.speed_kmh), battery=available(t,T_BATTERY,t.battery_pct);
    const bool power=available(t,T_POWER,t.power_w), temp=available(t,T_TEMP,t.temp_c);
    const lv_font_t* speedFont=velocity()?&dash_v96:(!apex()&&speed&&t.speed_kmh>=99.5f)?F48:&dash_speed_84;
    if(lv_obj_get_style_text_font(u.speed,0)!=speedFont)lv_obj_set_style_text_font(u.speed,speedFont,0);
    number(u.speed,t.speed_kmh,speed,"%.0f");
    set_label(u.speed_unit,speed&&t.speed_provisional&&!demo_enabled?(imperial?"mph*":"km/h*"):(imperial?"mph":"km/h"),speed&&t.speed_provisional&&!demo_enabled?0xF6AF6D:MUTED);
    if(u.scale_max)set_label(u.scale_max,imperial?"25":"40",UNAVAILABLE);
    number(u.battery,t.battery_pct,battery,"%.0f%%","--%");
    const bool batteryTest=battery&&t.battery_provisional&&!demo_enabled;
    set_label(u.battery_label,batteryTest?tr("BATTERY*","AKKU*","AKUM.*"):tr("BATTERY","AKKU","AKUMULATOR"),batteryTest?0xF6AF6D:MUTED);
    const lv_font_t* powerFont=velocity()?&dash_v32:power&&fabsf(t.power_w)>=999.5f?F22:(apex()?&lv_font_montserrat_32:F28);
    if(!velocity()&&lv_obj_get_style_text_font(u.power,0)!=powerFont)lv_obj_set_style_text_font(u.power,powerFont,0);
    number(u.power,t.power_w,power,"%.0f W","-- W");
    number(u.volts,t.voltage_v,available(t,T_VOLTAGE,t.voltage_v),"%.1f V","-- V");
    number(u.amps,t.current_a,available(t,T_CURRENT,t.current_a),"%.1f A","-- A");
    number(u.range,t.range_km,available(t,T_RANGE,t.range_km),imperial?"%.0f mi":"%.0f km",imperial?"-- mi":"-- km");
    number(u.trip,t.trip_km,available(t,T_TRIP,t.trip_km),imperial?"%.1f mi":"%.1f km",imperial?"-- mi":"-- km");
    number(u.odo,t.odo_km,available(t,T_ODO,t.odo_km),imperial?"%.1f mi":"%.1f km",imperial?"-- mi":"-- km");
    number(u.avg,t.avg_kmh,available(t,T_AVG,t.avg_kmh),imperial?"%.1f mph":"%.1f km/h",imperial?"-- mph":"-- km/h");
    number(u.temp,t.temp_c,temp,"%.0f\xC2\xB0" "C","--\xC2\xB0" "C");
    if(demo_enabled&&!velocity()) set_label(u.mode,"DEMO",0xF6AF6D);
    else if(!t.connected) set_label(u.mode,"OFFLINE",velocity()?TEXT:UNAVAILABLE);
    else if(!t.valid_mask) set_label(u.mode,tr("NO DATA","KEINE DATEN","BRAK DANYCH"),velocity()?TEXT:UNAVAILABLE);
    else if(!available(t,T_MODE) || t.mode<0 || t.mode>2) set_label(u.mode,tr("MODE --","MODUS --","TRYB --"),UNAVAILABLE);
    else {
        const char* modes[]={"ECO",tr("NORMAL","NORMAL","NORMALNY"),"SPORT"};
        set_label(u.mode,modes[t.mode]);
    }
    if(velocity()){
       update_ride(t);
       int step=imperial?6:10;
       if(speed&&t.speed_kmh>step*5)step=int(ceilf(t.speed_kmh/25))*5;
       for(int i=0;i<6;i++){char mark[12];snprintf(mark,sizeof(mark),"%d",i*step);set_label(speedMarks[i],mark);}
       update_gauge(speedGauge,speed?t.speed_kmh/(step*5):0,25);
       fit(u.mode,&dash_v16,81);fit(u.power,&dash_v32,110);fit(u.range,&dash_v32,143);fit(u.amps,&dash_v16,88);fit(u.battery,&dash_v32,110);
       for(auto* l:{u.trip,u.odo,u.avg,u.temp})fit(l,&dash_v22,107);
    }else update_gauge(speedGauge,speed?t.speed_kmh/(imperial?25.0f:40.0f):0,apex()?30:20);
    update_gauge(batteryGauge,battery?t.battery_pct/100.0f:0,10);
    // 1.2 kW is a fixed visual scale based on the stated peak rating, not a claim about the controller limit.
    update_gauge(motorGauge,power?fabsf(t.power_w)/1200.0f:0,10);
    const auto arrows=indicatorBlink.update(available(t,T_LEFT),t.left,available(t,T_RIGHT),t.right,lv_tick_get());
    icon_state(Left,arrows.left);
    icon_state(Right,arrows.right);
    icon_state(Ble,t.connected&&!demo_enabled?1:0);
    icon_state(Lamp,available(t,T_HEADLIGHT)?(t.headlight?1:0):-1);
    const bool cruise=available(t,T_CRUISE);
    set_label(u.cruise,cruise?(t.cruise_enabled?tr("CC ON","CC AN","CC WŁ"):tr("CC OFF","CC AUS","CC WYŁ")):"CC --",cruise?(t.cruise_enabled?GREEN:(velocity()?TEXT:0x7087A1)):UNAVAILABLE);
    icon_state(Battery,battery?static_cast<int>(fmaxf(0,fminf(100,t.battery_pct))):-1);
    icon_state(Temp,temp?1:-1);
    clock_update();
}

void ui_set_preferences(UiPreferences requested){
    requested=ui_preferences_decode(static_cast<uint8_t>(requested.theme),static_cast<uint8_t>(requested.language));
    if(ui_preferences_equal(preferences,requested))return;
    preferences=requested;
    palette=apex()?APEX:(preferences.theme==KineticTheme::Sport?SPORT:PRO);
    if(u.root){ui_init();ui_update(last_telemetry);}
}
void ui_set_theme(KineticTheme theme){ui_set_preferences({theme,preferences.language});}
void ui_set_language(UiLanguage language){ui_set_preferences({preferences.theme,language});}
UiPreferences ui_get_preferences(){return preferences;}
bool ui_take_preferences_change(UiPreferences& result){
    if(!pending)return false;
    pending=false;result=draft;return true;
}
void ui_set_demo(bool enabled) {
    if(demo_enabled==enabled) return;
    demo_enabled=enabled;
    if(u.root) {
        ui_init();ui_update(Telemetry{});  // Clear simulated readings immediately.
    }
}

bool ui_radio_menu_active(){
    return netPage==NetPage::Wifi||netPage==NetPage::Networks||netPage==NetPage::WifiForm||netPage==NetPage::Ota||netPage==NetPage::OtaConfirm;
}
void ui_set_networks(const UiBleSnapshot& ble,const UiWifiSnapshot& wifi){
    bool bleChange=memcmp(&bleState,&ble,sizeof(ble))!=0,wifiChange=memcmp(&wifiState,&wifi,sizeof(wifi))!=0;
    const bool sameSession=bleState.session==ble.session;
    if(netPage==NetPage::Ble&&ble.phase!=bleState.phase)pageIndex=0;
    bleState=ble;wifiState=wifi;
    if(netPage==NetPage::Peer&&bleChange){
        if(!ble.saved||ble.connected)open_net(NetPage::Ble);
        else render_net();
        return;
    }
    const bool editor=netPage==NetPage::LimitEditor;
    if((editor||netPage==NetPage::VehicleConfirm)&&(!sameSession||((editor||desired_field>=4)?!canDraft():!fieldReady(desired_field)))){
        open_net(netPage==NetPage::LimitEditor?NetPage::Advanced:confirm_from);return;
    }
    if(netPage==NetPage::VehicleConfirm)updateReview();
    if(netPage==NetPage::WifiForm&&ble.connected){open_net(NetPage::Wifi);return;}
    if(netPage==NetPage::OtaConfirm&&(!wifi.connected||wifi.ota_state!=uint8_t(OtaState::Available))){open_net(NetPage::Ota);return;}
    if((netPage==NetPage::Ble&&(bleChange||wifiChange))||((netPage==NetPage::Wifi||netPage==NetPage::Networks||netPage==NetPage::Ota)&&(wifiChange||bleChange))||((netPage==NetPage::Menu||netPage==NetPage::Advanced)&&bleChange))render_net();
}
bool ui_take_net_action(UiNetAction& a){
    if(nextNet.kind==UiNetKind::None)return false;
    a=nextNet;memset(&nextNet,0,sizeof(nextNet));return true;
}

void ui_set_nfc(const UiNfcSnapshot& nfc){
    const bool changed=memcmp(&nfc,&nfcState,sizeof(nfc))!=0;
    nfcState=nfc;if(changed&&netPage==NetPage::Nfc)render_net();
}
