#include "nfc.h"
#include "pn532_frame.h"
#include "capture.h"
#include <Wire.h>
#include <Preferences.h>
#include <atomic>
#include <mbedtls/md.h>
#include <esp_system.h>

namespace {
constexpr uint8_t ADDR=0x24;
enum class Stage:uint8_t{Disabled,Probe,Sam,Retries,Poll,Fault};
enum class Phase:uint8_t{Send,Ack,Reply};
std::atomic<Stage> stage{Stage::Disabled};
Phase phase=Phase::Send;
uint32_t due=0,deadline=0;
bool armed=false,tagPresent=false;
uint32_t armUntil=0,absentSince=0;
uint8_t lastTag[32]{},salt[32]{},keys[4][32]{};
uint8_t count=0,result=0,revision=0;
Preferences storage;
bool storageOK=false;
void event(const char* line){Serial.println(line);capture_record(line);}
void fail(const char* msg){stage.store(Stage::Fault);phase=Phase::Send;armed=false;tagPresent=false;event(msg);}
bool initStore(){
  if(storageOK)return true;
  if(!storage.begin("nfc-local",false))return false;
  if(storage.getBytesLength("salt")==32)storage.getBytes("salt",salt,32);
  else {
    // This salt is only for local UID pseudonymization, not authentication.
    esp_fill_random(salt,sizeof(salt));
    if(storage.putBytes("salt",salt,32)!=32){storage.end();return false;}
  }
  size_t size=storage.getBytesLength("tags");
  if(size<=sizeof(keys)&&size%32==0&&(!size||storage.getBytes("tags",keys,size)==size))count=size/32;
  else {storage.end();return false;}
  storageOK=true;return true;
}
bool hashTag(const uint8_t* uid,size_t n,uint8_t* digest){
  const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  return md&&mbedtls_md_hmac(md,salt,sizeof(salt),uid,n,digest)==0;
}
bool match(const uint8_t* a,const uint8_t* b){uint8_t v=0;for(size_t i=0;i<32;++i)v|=a[i]^b[i];return v==0;}
void observed(const uint8_t* uid,size_t n){
  uint8_t digest[32];if(!storageOK||!hashTag(uid,n,digest))return;
  absentSince=0;
  bool same=tagPresent&&match(digest,lastTag);
  if(same&&!armed)return;
  tagPresent=true;memcpy(lastTag,digest,32);
  int found=-1;for(int i=0;i<count;++i)if(match(keys[i],digest))found=i;
  if(armed){
    armed=false;
    if(found>=0){result=2;event("NFC tag already enrolled; UID not logged");return;}
    if(count==4){result=3;event("NFC enrollment list full");return;}
    memcpy(keys[count],digest,32);
    if(storage.putBytes("tags",keys,(count+1)*32)==(count+1)*32){result=1;++revision;++count;event("NFC test tag enrolled locally");}
    else {result=4;memset(keys[count],0,32);event("NFC enrollment storage failed");}
  }else if(found>=0){result=8;event("NFC enrolled tag recognized; local test only; scooter lock unchanged");}
  else {result=9;event("NFC unrecognized tag; no action; UID not logged");}
}
void noTag(){
  if(!tagPresent)return;
  if(!absentSince)absentSince=millis();
  if(uint32_t(millis()-absentSince)>450){tagPresent=false;memset(lastTag,0,32);absentSince=0;}
}
bool writeCmd(const uint8_t* command,size_t n){
  uint8_t frame[32];size_t len=pn532::encode(command,n,frame,sizeof(frame));
  if(!len)return false;
  Wire.beginTransmission(ADDR);Wire.write(frame,len);return Wire.endTransmission()==0;
}
// PN532 I2C status byte precedes every frame. Read a complete bounded frame
// in one transaction; discard the frame when RDY is not set.
int readFrame(uint8_t* out,size_t size){
  uint8_t received=Wire.requestFrom(ADDR,uint8_t(size+1));
  if(!received)return -1;
  int status=Wire.read();if(!(status&1)){while(Wire.available())Wire.read();return 0;}
  size_t n=0;while(Wire.available()&&n<size)out[n++]=Wire.read();
  return int(n);
}
const uint8_t probe[]={0x02},sam[]={0x14,0x01,0x14,0x00},
  retry[]={0x32,0x05,0xff,0x01,0x01},poll[]={0x4a,0x01,0x00};
const uint8_t* command(Stage s,size_t& n){
  switch(s){
    case Stage::Probe:n=sizeof(probe);return probe;
    case Stage::Sam:n=sizeof(sam);return sam;
    case Stage::Retries:n=sizeof(retry);return retry;
    default:n=sizeof(poll);return poll;
  }
}
bool timeReached(uint32_t t){return int32_t(millis()-t)>=0;}
}
const char* nfc_status(){
  switch(stage.load()){
    case Stage::Disabled:return "disabled";
    case Stage::Probe:case Stage::Sam:case Stage::Retries:return "initializing";
    case Stage::Poll:return "reader_ready";
    default:return "fault";
  }
}
bool nfc_command(const String& c){
  if(!c.startsWith("nfc ")){return false;}
  if(c=="nfc on"){
    if(stage.load()!=Stage::Disabled&&stage.load()!=Stage::Fault){Serial.println("NFC already enabled");return true;}
    if(!initStore()){fail("NFC local storage unavailable");return true;}
    result=0;stage.store(Stage::Probe);phase=Phase::Send;due=millis();event("NFC PN532 I2C probe started");return true;
  }
  if(c=="nfc off"){stage.store(Stage::Disabled);armed=false;tagPresent=false;event("NFC disabled");return true;}
  if(c=="nfc enroll"){
    if(stage.load()!=Stage::Poll){Serial.println("NFC enable reader first");return true;}
    if(tagPresent){result=6;Serial.println("Remove card first, then retry enrollment");return true;}
    result=0;armed=true;armUntil=millis()+30000;Serial.println("NFC enrollment armed for 30 seconds; present a test tag");return true;
  }
  if(c=="nfc status"){Serial.printf("NFC %s enrolled=%u arm=%d; no scooter lock writes\n",nfc_status(),count,armed);return true;}
  if(c=="nfc clear CONFIRM"){
    if(!initStore()||(!storage.remove("tags")&&storage.getBytesLength("tags")!=0)){Serial.println("NFC clear failed");return true;}
    result=0;++revision;count=0;memset(keys,0,sizeof(keys));armed=false;event("NFC local enrollment cleared");return true;
  }
  Serial.println("nfc on | nfc off | nfc enroll | nfc status | nfc clear CONFIRM");return true;
}
void nfc_tick(){
  const auto s=stage.load();if(s==Stage::Disabled||s==Stage::Fault)return;
  if(armed&&timeReached(armUntil)){armed=false;result=5;Serial.println("NFC enrollment expired");}
  if(!timeReached(due))return;
  size_t n;const uint8_t* cmd=command(s,n);
  if(phase==Phase::Send){
    if(!writeCmd(cmd,n)){fail("NFC I2C write failed; verify reader mode/wiring");return;}
    phase=Phase::Ack;due=millis()+4;deadline=millis()+150;return;
  }
  uint8_t frame[63]{};int available=readFrame(frame,phase==Phase::Ack?6:sizeof(frame));
  if(available<=0){
    if(timeReached(deadline))fail("NFC response timeout; restart reader/dashboard");
    else due=millis()+12;
    return;
  }
  if(phase==Phase::Ack){
    if(!pn532::isAck(frame,available)){fail("NFC invalid PN532 ACK");return;}
    phase=Phase::Reply;due=millis()+8;deadline=millis()+(s==Stage::Poll?1200:500);return;
  }
  pn532::Response response;
  if(!pn532::parse(frame,available,cmd[0],response)){fail("NFC invalid PN532 response");return;}
  if(s==Stage::Probe){if(response.length<4||response.data[0]!=0x32){fail("NFC unexpected firmware ID");return;}stage.store(Stage::Sam);}
  else if(s==Stage::Sam)stage.store(Stage::Retries);
  else if(s==Stage::Retries){stage.store(Stage::Poll);event("NFC PN532 reader ready (local recognition only)");}
  else {uint8_t uid[10]{};size_t len;if(pn532::uid(response,uid,len))observed(uid,len);else noTag();}
  phase=Phase::Send;due=millis()+(s==Stage::Poll?180:15);
}

UiNfcSnapshot nfc_ui_snapshot(){
  const auto s=stage.load();
  return {uint8_t(s==Stage::Disabled?0:s==Stage::Poll?2:s==Stage::Fault?3:1),count,armed,result,revision};
}

void nfc_cancel(){armed=false;result=0;}
void nfc_remove(uint8_t index,uint8_t expectedRevision){
  if(armed||!storageOK||index>=count||expectedRevision!=revision||stage.load()!=Stage::Poll){result=4;return;}
  uint8_t updated[4][32]={};
  for(unsigned i=0,k=0;i<count;++i)if(i!=index)memcpy(updated[k++],keys[i],32);
  size_t bytes=(count-1)*32;
  bool ok=bytes?storage.putBytes("tags",updated,bytes)==bytes:storage.remove("tags");
  if(!ok){result=4;return;}
  memcpy(keys,updated,sizeof(keys));--count;++revision;result=7;
}
