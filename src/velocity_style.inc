// Shared LVGL drawing primitives, in display pixels. No screen bitmaps.
constexpr uint32_t orange=0xff810d, cyan=0x13ebff, lime=0x58fa42, silver=0x8296a7;
bool velocity(){return preferences.theme==KineticTheme::Velocity;}
void slash(Pen p,int x,int y,int h,uint32_t c,int w=5){
    int a=h/2;P points[]={{x,y+h},{x+a,y},{x+a+w,y},{x+w,y+h}};polygon(p,points,c);
}
void bevel(Pen p,int x,int y,int w,int h,int k,uint32_t c,int width=1){
    int r=x+w-1,b=y+h-1;
    P edge[]={{x+k,y},{r-k,y},{r,y+k},{r,b-k},{r-k,b},{x+k,b},{x,b-k},{x,y+k}};
    stroke(p,edge,c,width);
}
void chrome(lv_event_t* e){
    auto* b=lv_event_get_target_obj(e);auto p=get_pen(e);
    int w=lv_obj_get_width(b),h=lv_obj_get_height(b);
    bool focus=lv_obj_has_state(b,LV_STATE_CHECKED)||lv_obj_has_state(b,LV_STATE_PRESSED);
    bool tile=lv_event_get_user_data(e);
    if(lv_obj_has_state(b,LV_STATE_DISABLED))focus=false;
    int k=h<36?5:tile?13:9;
    int r=w-1,s=h-1;
    lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);d.bg_grad.dir=LV_GRAD_DIR_VER;
    d.bg_grad.stops[0].color=lv_color_hex(focus?0xff8e0b:0x161e26);
    d.bg_grad.stops[1].color=lv_color_hex(focus?0xa23400:0x090d11);
    d.bg_grad.stops[0].opa=d.bg_grad.stops[1].opa=LV_OPA_COVER;
    d.bg_grad.stops[1].frac=255;d.bg_grad.stops_count=2;
    lv_area_t a{p.x+2,p.y+2,p.x+r-2,p.y+s-2};lv_draw_rect(p.layer,&d,&a);
    for(int i=0;i<4;i++){int x=i&1?r:0,y=i&2?s:0;triangle(p,{x,y},{x+(x?-k:k),y},{x,y+(y?-k:k)},BG);}
    bevel(p,2,2,w-4,h-4,k-1,focus?0xdb5803:0x344452,3);
    bevel(p,1,1,w-2,h-2,k,focus?0xffc15e:0x768ca1);
    bevel(p,4,4,w-8,h-8,k-2,focus?0xf27a00:0x17242f);
    line(p,{k,1},{w/2,1},focus?0xffdda8:0xa0adbc);
    if(tile&&!focus){
      P edge[]={{5,h*2/3},{5,k+7},{k+6,6},{w/3,6}};stroke(p,edge,orange,2,false);
      P glint[]={{w/2,s-5},{r-49,s-5},{r-44,s-9},{r-12,s-9}};stroke(p,glint,cyan,1,false);
      slash(p,r-44,5,8,0x435361);slash(p,r-36,5,8,0x435361);
    }
}
lv_obj_t* card_bg(int x,int y,int w,int h,bool tile=false){
    auto* b=panel(net,x,y,w,h);lv_obj_add_event_cb(b,chrome,LV_EVENT_DRAW_MAIN,(void*)intptr_t(tile));return b;
}
void enabled(lv_obj_t* b,bool on){
    if(on)lv_obj_remove_state(b,LV_STATE_DISABLED);else lv_obj_add_state(b,LV_STATE_DISABLED);
}
void select_btn(lv_obj_t* b,bool on){
    if(on)lv_obj_add_state(b,LV_STATE_CHECKED);else lv_obj_remove_state(b,LV_STATE_CHECKED);
}
lv_obj_t* action(lv_obj_t* parent,int x,int y,int w,int h,const char* caption,lv_event_cb_t event,void* data=nullptr,const lv_font_t* font=&dash_v16,bool tile=false){
    auto* b=lv_button_create(parent);lv_obj_remove_style_all(b);
    lv_obj_set_pos(b,x,y);lv_obj_set_size(b,w,h);lv_obj_remove_flag(b,LV_OBJ_FLAG_CHECKABLE);
    lv_obj_set_style_text_opa(b,LV_OPA_50,LV_STATE_DISABLED);
    lv_obj_add_event_cb(b,chrome,LV_EVENT_DRAW_MAIN,(void*)intptr_t(tile));
    if(caption[0]){auto* l=label(b,0,0,w-8,font,TEXT,caption,LV_TEXT_ALIGN_CENTER);lv_obj_center(l);}
    lv_obj_add_event_cb(b,event,LV_EVENT_CLICKED,data);return b;
}
void primary(lv_obj_t* b){select_btn(b,true);}
void sym(lv_obj_t* b,int x,int y,int w,const char* s,uint32_t c=TEXT,const lv_font_t* f=&lv_font_montserrat_24){label(b,x,y,w,f,c,s,LV_TEXT_ALIGN_CENTER);}
void ribbon(lv_event_t* e){
    auto p=get_pen(e);P top[]={{0,12},{11,1},{468,1},{479,12}};stroke(p,top,0x45596b,3,false);
    P trim[]={{0,62},{10,54},{469,54},{479,62}};stroke(p,trim,orange,2,false);
    line(p,{66,11},{66,43},silver);slash(p,314,17,21,orange);slash(p,322,17,21,0xc3530b);
}
void pictogram(lv_event_t* e){
    Pen p=get_pen(e);int id=int(intptr_t(lv_event_get_user_data(e)));
    if(id==0){
      P a[]={{5,8},{24,24},{14,31},{14,1},{24,8},{5,24}};stroke(p,a,TEXT,3,false);
    }else if(id==2){
      for(int i=0;i<4;i++){
        int r=5+4*i;
        for(int j=-4;j<4;j++){
          float a=j*.18f,b=a+.18f;
          line(p,{int(7+r*cosf(a)),int(16+r*sinf(a))},{int(7+r*cosf(b)),int(16+r*sinf(b))},TEXT,3);
        }
      }
    }else if(id==4){
      P a[]={{0,16},{7,16},{12,5},{18,27},{23,14},{31,14}};stroke(p,a,TEXT,3,false);
    }else if(id==3){
      rect(p,9,9,15,15,BG,8,TEXT);
      for(int i=0;i<8;i++){float a=i*.785398f;line(p,{int(16+11*cosf(a)),int(16+11*sinf(a))},{int(16+16*cosf(a)),int(16+16*sinf(a))},TEXT,2);}
    }
}
void emblem(lv_obj_t* b,int x,int y,int id){
    if(id==1||id==5){sym(b,x-3,y,38,id==1?LV_SYMBOL_WIFI:LV_SYMBOL_SETTINGS,TEXT,&lv_font_montserrat_28);return;}
    auto* v=panel(b,x,y,33,33);lv_obj_add_event_cb(v,pictogram,LV_EVENT_DRAW_MAIN,(void*)intptr_t(id));
}
void divider(lv_obj_t* b,int x,int y,int h){auto* v=panel(b,x,y,1,h);lv_obj_set_style_bg_color(v,lv_color_hex(silver),0);lv_obj_set_style_bg_opa(v,LV_OPA_COVER,0);}
