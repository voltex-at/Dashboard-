#include "board_display.h"
#include "ft6336_touch.h"
#include <Arduino.h>
#include <Wire.h>
#include <Arduino_GFX_Library.h>
#include <lvgl.h>
#include <esp_heap_caps.h>
#include "dashboard_lvgl_pool.h"
#include "memory_diag.h"

namespace {
constexpr int W=480,H=320,LINES=24;
constexpr int BL=6, SDA_PIN=8,SCL_PIN=7;
constexpr uint8_t IO=0x20, TOUCH=0x38;
Arduino_DataBus* bus = new Arduino_ESP32SPI(3, GFX_NOT_DEFINED, 5, 1, 2);
Arduino_GFX* gfx = new Arduino_ST7796(bus,GFX_NOT_DEFINED,1,true,320,480);
uint16_t* buf=nullptr;
void* lvglPool=nullptr;
uint8_t mapping=0;
bool trace=false,touch_ready=false,bus_ready=false,pressed=false,holdUntilRelease=false;
uint8_t vendor=0,chip=0,fw=0;
bool flushed=false,validTouch=false;
uint32_t touchStamp=0;
uint32_t frames=0,errors=0,invalid=0,touches=0,lastPrint=0;
uint16_t lastRawX=0,lastRawY=0;
int16_t lastX=0,lastY=0;
uint32_t tick_cb(){return millis();}
bool readreg(uint8_t address,uint8_t reg,uint8_t* d,uint8_t n,bool stop=false){
  Wire.beginTransmission(address);Wire.write(reg);
  if(Wire.endTransmission(stop)!=0)return false;
  const auto count=Wire.requestFrom(address,n);
  if(count!=n){while(Wire.available())Wire.read();return false;}
  for(uint8_t i=0;i<n;i++){int b=Wire.read();if(b<0)return false;d[i]=uint8_t(b);}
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
bool init_touch(){
  vendor=chip=fw=0;
  // Waveshare's Arduino FT6x36 example uses STOP after the register-address write,
  // full 0x00..0x0f data reads, vendor/chip probes, and a touch threshold of 60.
  // Reference: waveshareteam/ESP32-S3-Touch-LCD-3.5 (SensorLib TouchDrvFT6X36).
  if(!readreg(TOUCH,0xa8,&vendor,1,true)||!readreg(TOUCH,0xa3,&chip,1,true)){
    Serial.println("TOUCH 0x38: I2C ID read failed; LCD stays usable");
    return false;
  }
  readreg(TOUCH,0xa6,&fw,1,true);
  bool known=vendor==0x11&&(chip==0x06||chip==0x36||chip==0x64||chip==0x33);
  if(known&&!write_reg(TOUCH,0x80,60))Serial.println("TOUCH threshold write failed");
  if(!known)Serial.println("TOUCH unknown controller ID; read-only FT6x36 diagnostic");
  uint8_t p[16]{};
  bool ok=readreg(TOUCH,0,p,sizeof(p),true);
  Serial.printf("TOUCH probe I2C=0x38 vendor=0x%02X chip=0x%02X fw=0x%02X frame=%s map=%u\n",unsigned(vendor),unsigned(chip),unsigned(fw),ok?"OK":"FAIL",unsigned(mapping));
  return ok;
}
void flush(lv_display_t* d,const lv_area_t* a,uint8_t* pixels){
  const int w=a->x2-a->x1+1,h=a->y2-a->y1+1;
  gfx->draw16bitRGBBitmap(a->x1,a->y1,reinterpret_cast<uint16_t*>(pixels),w,h);
  if(lv_display_flush_is_last(d))flushed=true;
  lv_display_flush_ready(d);
}
void touch_read(lv_indev_t*,lv_indev_data_t* data){
  // Always supply the last good point on release; LVGL uses it for click dispatch.
  data->point.x=lastX;data->point.y=lastY;
  data->state=LV_INDEV_STATE_RELEASED;
  uint8_t p[16]{};
  validTouch=false;
  bool ok=readreg(TOUCH,0,p,sizeof(p),true);
  const uint32_t now=millis();
  if(!ok){
    ++errors;touch_ready=false;
    if(pressed){holdUntilRelease=true;pressed=false;}
    if(trace&&now-lastPrint>=500){Serial.printf("TOUCH I2C read error (total=%lu)\n",(unsigned long)errors);lastPrint=now;}
    return;
  }
  touch_ready=true;++frames;
  const auto s=ft6336_decode(p,sizeof(p));
  if(s.state==TouchFrameState::Released){
    validTouch=true;touchStamp=now;
    if(pressed&&trace)Serial.println("TOUCH release");
    pressed=false;holdUntilRelease=false;return;
  }
  if(s.state==TouchFrameState::Invalid){
    ++invalid;
    if(pressed){holdUntilRelease=true;pressed=false;}
    if(trace&&now-lastPrint>=250){Serial.printf("TOUCH invalid frame count=%u event=%u\n",unsigned(s.count),unsigned(p[3]>>6));lastPrint=now;}
    return;
  }
  lastRawX=s.x;lastRawY=s.y;
  const auto mapped=touch_map(s.x,s.y,mapping);
  if(!mapped.valid){
    ++invalid;
    if(pressed){holdUntilRelease=true;pressed=false;}
    if(trace&&now-lastPrint>=150){Serial.printf("TOUCH raw=(%u,%u) OUT_OF_RANGE map=%u\n",unsigned(s.x),unsigned(s.y),unsigned(mapping));lastPrint=now;}
    return;
  }
  validTouch=true;touchStamp=now;
  if(holdUntilRelease)return;
  lastX=mapped.x;lastY=mapped.y;
  data->point.x=lastX;data->point.y=lastY;data->state=LV_INDEV_STATE_PRESSED;
  ++touches;
  if(trace&&(!pressed||now-lastPrint>=120)){
    Serial.printf("TOUCH raw=(%u,%u) screen=(%d,%d) map=%u fingers=%u\n",unsigned(s.x),unsigned(s.y),int(lastX),int(lastY),unsigned(mapping),unsigned(s.count));lastPrint=now;
  }
  pressed=true;
}
}
extern "C" void* dashboard_lvgl_pool_alloc(size_t bytes){
  return bytes==LV_MEM_SIZE?lvglPool:nullptr;
}
bool board_touch_set_map(uint8_t mode){
  if(mode>7)return false;
  mapping=mode;pressed=false;holdUntilRelease=true;
  Serial.printf("TOUCH map=%u; lift finger before testing\n",unsigned(mode));
  return true;
}
void board_touch_status(){
  Serial.printf("TOUCH %s I2C=0x38 vendor=0x%02X chip=0x%02X fw=0x%02X map=%u frames=%lu errors=%lu invalid=%lu touch_samples=%lu raw=(%u,%u) screen=(%d,%d) trace=%s\n",
    touch_ready?"READY":"NO DATA",unsigned(vendor),unsigned(chip),unsigned(fw),unsigned(mapping),
    (unsigned long)frames,(unsigned long)errors,(unsigned long)invalid,(unsigned long)touches,
    unsigned(lastRawX),unsigned(lastRawY),int(lastX),int(lastY),trace?"ON":"OFF");
}
void board_touch_trace(bool enable){trace=enable;lastPrint=0;Serial.println(enable?"TOUCH trace ON (USB only)":"TOUCH trace OFF");}
bool board_touch_reinit(){
  if(!bus_ready){Serial.println("TOUCH: I2C bus unavailable");return false;}
  pressed=false;holdUntilRelease=true;
  touch_ready=init_touch();return touch_ready;
}
bool board_display_healthy(){
  return flushed&&touch_ready&&validTouch&&uint32_t(millis()-touchStamp)<=500;
}
bool board_display_begin(){
  pinMode(BL,OUTPUT);digitalWrite(BL,LOW);
  // The factory Arduino example defaults to 100 kHz on the shared I2C bus.
  if(!Wire.begin(SDA_PIN,SCL_PIN,100000)){Serial.println("I2C begin failed");return false;}
  bus_ready=true;
  Wire.setTimeOut(30);
  if(!reset_lcd()){Serial.println("LCD reset expander unavailable");return false;}
  if(!gfx->begin(40000000)){Serial.println("LCD begin failed");return false;}
  gfx->fillScreen(0);
  touch_ready=init_touch(); // Don't fail the whole dashboard when touch is unplugged.
  // Keep the SPI partial draw buffer readable from internal RAM. Move the
  // 100 KiB object/TLSF arena out of DRAM so Wi-Fi and Bluedroid have room.
  buf=(uint16_t*)heap_caps_malloc(W*LINES*sizeof(uint16_t),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  if(!buf){Serial.println("LVGL internal draw buffer allocation failed");return false;}
  lvglPool=heap_caps_malloc(LV_MEM_SIZE,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!lvglPool){heap_caps_free(buf);buf=nullptr;Serial.println("LVGL PSRAM pool allocation failed; display disabled, serial still usable");return false;}
  Serial.printf("LVGL pool=%u bytes PSRAM, draw buffer=%u bytes internal\n",unsigned(LV_MEM_SIZE),unsigned(W*LINES*sizeof(uint16_t)));
  lv_init();lv_tick_set_cb(tick_cb);
  char line[180];heap_format(line,sizeof(line),"display_ready");Serial.println(line);
  auto d=lv_display_create(W,H);
  if(!d)return false;
  lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(d,flush);
  lv_display_set_buffers(d,buf,nullptr,W*LINES*sizeof(uint16_t),LV_DISPLAY_RENDER_MODE_PARTIAL);
  auto touch=lv_indev_create();
  if(!touch)return false;
  lv_indev_set_type(touch,LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(touch,touch_read);
  lv_indev_set_display(touch,d);
  digitalWrite(BL,HIGH);
  return true;
}
