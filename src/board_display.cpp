#include "board_display.h"
#include <Arduino.h>
#include <Wire.h>
#include <Arduino_GFX_Library.h>
#include <lvgl.h>
#include <esp_heap_caps.h>

namespace {
constexpr int W=480,H=320,LINES=24;
constexpr int BL=6, SDA_PIN=8,SCL_PIN=7;
constexpr uint8_t IO=0x20, TOUCH=0x38;
Arduino_DataBus* bus = new Arduino_ESP32SPI(3, GFX_NOT_DEFINED, 5, 1, 2);
Arduino_GFX* gfx = new Arduino_ST7796(bus,GFX_NOT_DEFINED,1,true,320,480);
uint16_t* buf=nullptr;
uint32_t tick_cb(){return millis();}
bool readreg(uint8_t address,uint8_t reg,uint8_t* d,uint8_t n){
  Wire.beginTransmission(address);Wire.write(reg);
  if(Wire.endTransmission(false)!=0)return false;
  if(Wire.requestFrom(address,n)!=n)return false;
  for(uint8_t i=0;i<n;i++)d[i]=Wire.read();
  return true;
}
bool write_reg(uint8_t address,uint8_t reg,uint8_t v){
  Wire.beginTransmission(address);Wire.write(reg);Wire.write(v);
  return Wire.endTransmission()==0;
}
bool reset_lcd(){
  // LCD reset is expander P1; preserve other expander outputs.
  uint8_t outs=0,config=0;
  if(!readreg(IO,1,&outs,1)||!readreg(IO,3,&config,1))return false;
  if(!write_reg(IO,1,outs|2)||!write_reg(IO,3,config&~2u))return false;
  delay(10);if(!write_reg(IO,1,outs&~2u))return false;
  delay(30);if(!write_reg(IO,1,outs|2))return false;
  delay(150);return true;
}
void flush(lv_display_t* d,const lv_area_t* a,uint8_t* pixels){
  const int w=a->x2-a->x1+1,h=a->y2-a->y1+1;
  gfx->draw16bitRGBBitmap(a->x1,a->y1,reinterpret_cast<uint16_t*>(pixels),w,h);
  lv_display_flush_ready(d);
}
void touch_read(lv_indev_t*,lv_indev_data_t* data){
  uint8_t p[5];
  data->state=LV_INDEV_STATE_RELEASED;
  if(!readreg(TOUCH,2,p,5)||!(p[0]&0xf))return;
  const int raw_x=((p[1]&0x0f)<<8)|p[2],raw_y=((p[3]&0x0f)<<8)|p[4];
  if(raw_x<0||raw_x>=320||raw_y<0||raw_y>=480)return;
  data->point.x=479-raw_y;data->point.y=raw_x;
  data->state=LV_INDEV_STATE_PRESSED;
}
}
bool board_display_begin(){
  pinMode(BL,OUTPUT);digitalWrite(BL,LOW);
  Wire.begin(SDA_PIN,SCL_PIN,400000);
  if(!reset_lcd()){Serial.println("LCD reset expander unavailable");return false;}
  if(!gfx->begin(40000000)){Serial.println("LCD begin failed");return false;}
  gfx->fillScreen(0);
  lv_init();lv_tick_set_cb(tick_cb);
  buf=(uint16_t*)heap_caps_malloc(W*LINES*sizeof(uint16_t),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  if(!buf){Serial.println("LVGL buffer allocation failed");return false;}
  auto d=lv_display_create(W,H);
  lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(d,flush);
  lv_display_set_buffers(d,buf,nullptr,W*LINES*sizeof(uint16_t),LV_DISPLAY_RENDER_MODE_PARTIAL);
  auto touch=lv_indev_create();
  lv_indev_set_type(touch,LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(touch,touch_read);
  lv_indev_set_display(touch,d);
  digitalWrite(BL,HIGH);
  return true;
}
