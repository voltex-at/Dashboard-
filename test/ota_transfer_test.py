"""Host exercise of actual transfer and slot switching code, simulated radio and ESP partitions."""
import subprocess,tempfile,sys
from pathlib import Path
s=Path(sys.argv[1]).read_text()
def take(a,b):return s[s.index(a):s.index(b,s.index(a))]
code=r"""
#include <cassert>
#include <vector>
#include <cstring>
#include <string>
#include <cstdio>
#include <cstdint>
#include <openssl/sha.h>
#include "ota.h"
using namespace std;
using esp_ota_handle_t=int;
enum {ESP_OK=0, WL_CONNECTED=1};
struct WiFiType {int status(){return WL_CONNECTED;}} WiFi;
struct Partition { unsigned address,size; };
Partition active{0x10000,0x300000},other{0x310000,0x300000};
Partition *esp_ota_get_running_partition(){return &active;}
Partition *esp_ota_get_next_update_partition(void*){return &other;}
int scenario=0;
bool selected=false,aborted=false,begun=false;
vector<uint8_t> image,slot,network;
size_t cursor=0;
int esp_ota_begin(const Partition* p,size_t size,int* h){
 assert(p->address!=active.address && size<=p->size);begun=true;*h=1;slot.clear();return 0;
}
int esp_ota_write(int,const uint8_t* d,size_t n){slot.insert(slot.end(),d,d+n);return scenario==3?1:0;}
void esp_ota_abort(int){aborted=true;}
int esp_ota_end(int){assert(slot==image);return scenario==4?1:0;}
int esp_ota_set_boot_partition(const Partition* p){assert(p==&other);selected=true;return 0;}
struct WiFiClientSecure{bool connected(){return cursor<network.size();}};
struct HTTPClient{
 int getSize(){return image.size()+(scenario==5);}
 HTTPClient* getStreamPtr(){return this;}
 int available(){return network.size()-cursor;}
 int read(uint8_t* d,size_t len){size_t n=min(min(len,network.size()-cursor),size_t(901));memcpy(d,network.data()+cursor,n);cursor+=n;return n;}
 void end(){}
};
bool startGet(HTTPClient&,WiFiClientSecure&,const char*,int& code){code=200;return true;}
uint32_t millis(){return cursor/20;}
void vTaskDelay(int){}
int pdMS_TO_TICKS(int v){return v;}
void taskYIELD(){}
using mbedtls_sha256_context=SHA256_CTX;
void mbedtls_sha256_init(SHA256_CTX*){}
void mbedtls_sha256_free(SHA256_CTX*){}
int DB_SHA256_START(SHA256_CTX* p,int){return SHA256_Init(p)==1?0:1;}
int DB_SHA256_UPDATE(SHA256_CTX* p,const uint8_t* d,size_t n){return SHA256_Update(p,d,n)==1?0:1;}
int DB_SHA256_FINISH(SHA256_CTX* p,uint8_t* out){return SHA256_Final(out,p)==1?0:1;}
OtaStatus state;
void fail(const char*){state.state=OtaState::Error;}
void setState(OtaState v,const char*,int i){state.state=v;state.progress=i;}
"""
code+=take('constexpr uint32_t kDownloadLimitMs','enum Command')+'Manifest candidate;\n'+take('bool parseVersion','bool boardToken')+take('void installUpdate()','void workerLoop')
code+=r"""
int main(int argc,char** argv){
 assert(argc==2);FILE* file=fopen(argv[1],"rb");assert(file);int n;while((n=fgetc(file))!=EOF)image.push_back(n);fclose(file);
 Version a,b;assert(parseVersion("0.4.7",a)&&parseVersion("0.4.8",b));assert(newer(b,a)&&!newer(a,b)&&!newer(a,a));assert(!parseVersion("0.4.8-dev",b));
 candidate.size=image.size();SHA256(image.data(),image.size(),candidate.digest);
 for(scenario=0;scenario<8;scenario++){
  selected=aborted=begun=false;cursor=0;network=image;other={0x310000,0x300000};
  if(scenario==1)network[267]^=1;
  if(scenario==2)network.resize(image.size()/2);
  if(scenario==6)other=active;
  if(scenario==7)other.size=1;
  installUpdate();
  assert(selected==(scenario==0));
  assert(begun==(scenario<5));
  assert(aborted==(scenario>=1&&scenario<=3));
  assert(state.state==(scenario==0?OtaState::ReadyToReboot:OtaState::Error));
 }
 puts("PASS: actual version and install functions with simulated transport and slots. Valid transfer, corrupt, interrupted, flash error, validator error, length, active slot, oversize.");
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'sim.cpp';p.write_text(code)
 subprocess.run(['g++','-std=c++17','-Wno-deprecated-declarations','-I'+str(Path(sys.argv[1]).resolve().parents[1]/'include'),str(p),'-o',d+'/sim','-lcrypto'],check=True)
 subprocess.run([d+'/sim',sys.argv[2]],check=True)
