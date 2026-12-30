struct RideColors { uint32_t main,dark,light,panel,edge,base; };
constexpr RideColors rides[]={
    {0x00caff,0x0053b0,0x86faff,0x0a365a,0x148cd2,0x041329},
    {orange,0x943704,0xffba57,0x202c37,0x526576,0x0c1117},
    {0xff2439,0x980722,0xff9494,0x471423,0xbf263a,0x1b0a12},
    {0x8194a4,0x283540,0xcfdcec,0x202b34,0x536672,0x0d1218}
};
int rideIndex=3;
void update_ride(const Telemetry& t){
    const int next=available(t,T_MODE)&&t.mode>=0&&t.mode<=2?t.mode:3;
    if(next==rideIndex)return;
    rideIndex=next;
    lv_obj_invalidate(u.background);
    lv_obj_invalidate(speedGauge.obj);
    lv_obj_invalidate(motorGauge.obj);
}
void cockpit(lv_event_t* e){
    const auto& ride=rides[rideIndex];
    Pen p=get_pen(e);
    P top[]={{0,12},{12,1},{467,1},{479,12}};stroke(p,top,0x354351,3,false);
    P trim[]={{0,51},{8,43},{471,43},{479,51}};stroke(p,trim,ride.main,2,false);
    P mode[]={{12,29},{23,11},{112,11},{100,34},{12,34}};polygon(p,mode,ride.dark);stroke(p,mode,ride.main);
    for(int i=0;i<3;i++)slash(p,99+7*i,11,23,i==2?ride.dark:ride.main,4);
    for(int x:{135,218,276,339,428})line(p,{x,10},{x,34},0x50606e);
    for(int side=0;side<2;side++){
        auto m=[side](int x,int y)->P{return {side?479-x:x,y};};
        P wing[]={m(0,61),m(52,61),m(140,167),m(102,253),m(19,253),m(0,232)};
        polygon(p,wing,ride.panel);stroke(p,wing,ride.edge);
        P inner[]={m(-1,69),m(49,69),m(133,167),m(99,246),m(25,246),m(-1,223)};
        polygon(p,inner,ride.base);for(int j=2;j<5;j++)line(p,inner[0],inner[j],ride.base,2);stroke(p,inner,0x080a0c,2);
        line(p,m(62,70),m(126,148),ride.main,2);
        P detail[]={m(9,133),m(15,127),m(80,127),m(91,138)};stroke(p,detail,ride.main,1,false);
        P leg[]={m(16,215),m(92,215),m(101,224)};stroke(p,leg,cyan,1,false);
        line(p,m(25,246),m(99,244),0x6da2b7);
        int x=side?412:21;
        rect(p,x,84,31,20,BG,3,TEXT);rect(p,x+10,81,12,4,BG,1,TEXT);
        if(side){rect(p,x-4,89,4,9,BG,1,TEXT);rect(p,x+31,89,4,9,BG,1,TEXT);}
        slash(p,x+11,87,13,ride.main,4);
    }
    P ledge[]={{129,245},{158,205},{321,205},{350,245},{340,258},{139,258}};
    polygon(p,ledge,ride.base);for(int j=2;j<5;j++)line(p,ledge[0],ledge[j],ride.base,2);stroke(p,ledge,ride.edge);line(p,{132,245},{155,215},ride.main,2);line(p,{348,245},{325,215},ride.main,2);
    P sill[]={{0,273},{9,265},{470,265},{479,273}};stroke(p,sill,ride.main,2,false);
    bevel(p,2,269,476,50,12,ride.edge,2);
    for(int i=0;i<4;i++){slash(p,19+119*i,277,8,ride.main);if(i)line(p,{120*i,277},{120*i,312},silver);}
}
void velocity_gauge(lv_event_t* e){
    const auto& ride=rides[rideIndex];
    auto& g=*static_cast<Gauge*>(lv_event_get_user_data(e));auto p=get_pen(e);
    if(g.kind==2){
        auto y=[](int x){return 9+(x-125)*(x-125)/670;};
        for(int i=0;i<25;i++){
            int x=7+i*9;int z=x+8;
            P cell[]={{x,y(x)},{z,y(z)},{z-4,y(z)+11},{x-4,y(x)+11}};
            polygon(p,cell,i<g.count?ride.main:0x26323b);line(p,cell[0],cell[2],i<g.count?ride.main:0x26323b,2);
            line(p,{x,y(x)},{z,y(z)},i<g.count?ride.light:0x455362);
            line(p,{x,y(x)-2},{x,y(x)-(i%5==0?9:5)},TEXT);
        }
        line(p,{232,y(232)-2},{232,y(232)-9},TEXT);
    }else{
      bevel(p,0,0,106,21,5,silver);
      for(int i=0;i<10;i++)slash(p,4+i*9,4,13,i<g.count?(g.kind?ride.main:lime):0x293440,6);
    }
}
void vg(Gauge& g,int kind,int x,int y){
    g.kind=kind;g.count=0;g.obj=panel(u.root,x,y,kind==2?240:107,kind==2?46:22);
    lv_obj_add_event_cb(g.obj,velocity_gauge,LV_EVENT_DRAW_MAIN,&g);
}
lv_obj_t* speedMarks[6]{};
void velocity_init(){
    lv_obj_add_event_cb(u.background,cockpit,LV_EVENT_DRAW_MAIN,nullptr);
    auto mid=[](int x,int y,int w,const lv_font_t* f,const char* s,uint32_t c=TEXT){return label(u.root,x,y,w,f,c,s,LV_TEXT_ALIGN_CENTER);};
    u.mode=mid(14,13,88,&dash_v16,"--");
    create_icon(Left,u.root,148,12,26,21);create_icon(Right,u.root,183,12,26,21);
    create_icon(Ble,u.root,239,10,17,24);create_icon(Lamp,u.root,292,11,30,22);
    u.cruise=mid(342,13,83,&dash_v16,"CC --");
    auto* gear=panel(u.root,430,0,50,45);lv_obj_add_flag(gear,LV_OBJ_FLAG_CLICKABLE);
    sym(gear,2,8,44,LV_SYMBOL_SETTINGS);lv_obj_add_event_cb(gear,open_settings,LV_EVENT_CLICKED,nullptr);
    vg(speedGauge,2,121,66);
    for(int i=0;i<6;i++)speedMarks[i]=mid(111+i*45,50+(2*i-5)*(2*i-5)*3/4,32,F12,"");
    u.speed=mid(124,80,228,&dash_v96,"--");
    u.speed_unit=mid(167,178,146,&dash_v16,"km/h",MUTED);
    u.battery_label=mid(2,106,89,F12,tr("BATTERY","AKKU","AKK."),MUTED);
    mid(392,106,86,F12,tr("POWER","LEISTUNG","MOC"),MUTED);
    u.battery=mid(2,135,114,&dash_v32,"--%");
    u.power=mid(357,135,115,&dash_v32,"-- W");
    vg(batteryGauge,0,8,182);vg(motorGauge,1,365,182);
    u.volts=mid(4,218,96,&dash_v16,"-- V");u.amps=mid(380,218,96,&dash_v16,"-- A");
    mid(157,207,166,F12,tr("EST. RANGE","REICHWEITE ~","ZASIĘG ~"),MUTED);
    u.range=mid(149,219,182,&dash_v32,"-- km");
    u.clock=mid(353,46,53,F12,"");
    auto* demo=mid(72,46,53,F12,"DEMO",cyan);if(!demo_enabled)lv_obj_add_flag(demo,LV_OBJ_FLAG_HIDDEN);
    const char* names[]={tr("TRIP","TOUR","TRASA"),tr("ODO","GESAMT","PRZEBIEG"),tr("AVG","SCHNITT","ŚREDNIA"),tr("CTRL","REGLER","STER.")};
    lv_obj_t** vals[]={&u.trip,&u.odo,&u.avg,&u.temp};
    for(int i=0;i<4;i++){label(u.root,33+i*119,273,85,F12,MUTED,names[i]);*vals[i]=mid(4+119*i,286,114,&dash_v22,"--");}
}
