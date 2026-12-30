"""Use the actual startup guard and OTA confirmation function with stub ESP-IDF calls."""
from pathlib import Path
import tempfile
import subprocess

main = Path("src/main.cpp").read_text()
assert main.index("boot_guard_begin();") < main.index("displayOk=board_display_begin();")
assert main.index("boot_guard_poll(") < main.index("while(Serial.available())")
assert "nvsOk=prefsOk&&nvsReadable()" in main and "displayOk&&nvsOk&&board_display_healthy()&&" in main and "pure_ble_worker_ready()&&ota_worker_ready()" in main
ota = Path("src/ota.cpp").read_text()
body = ota[ota.index("bool ota_mark_healthy() {"):]
src = r"""
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include "ota.h"
#include "boot_guard.h"
#define CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE 1
#define CONFIG_APP_ROLLBACK_ENABLE 1
using esp_err_t=int;
enum {ESP_OK=0,ESP_ERR_NOT_FOUND=1};
struct esp_partition_t {} running;
enum esp_ota_img_states_t {ESP_OTA_IMG_UNDEFINED,ESP_OTA_IMG_PENDING_VERIFY,ESP_OTA_IMG_VALID,ESP_OTA_IMG_INVALID,ESP_OTA_IMG_ABORTED};
esp_ota_img_states_t actual=ESP_OTA_IMG_PENDING_VERIFY;
int64_t nowUs=0;
int rc=0,attempts=0,rollbacks=0,resets=0,failTimer=0,failMark=0;
bool active=false;
struct esp_timer_create_args_t {void (*callback)(void*);const char* name;};
using esp_timer_handle_t=void*;
void (*timerCallback)(void*)=nullptr;
int64_t esp_timer_get_time(){return nowUs;}
int esp_timer_create(esp_timer_create_args_t* a,esp_timer_handle_t* p){
    timerCallback=a->callback;*p=&active;return failTimer==1;
}
int esp_timer_start_once(void*,int64_t delay){
    assert(delay==20000000);active=failTimer!=2;return !active;
}
void esp_timer_stop(void*){active=false;}
void esp_timer_delete(void*){assert(!active);}
void esp_restart(){++resets;}
const esp_partition_t* esp_ota_get_running_partition(){return &running;}
int esp_ota_get_state_partition(const esp_partition_t*,esp_ota_img_states_t* s){*s=actual;return rc;}
int esp_ota_mark_app_valid_cancel_rollback(){
    assert(actual==ESP_OTA_IMG_PENDING_VERIFY);
    ++attempts;
    if(failMark)return 1;
    actual=ESP_OTA_IMG_VALID;return 0;
}
int esp_ota_mark_app_invalid_rollback_and_reboot(){++rollbacks;return 1;}
"""
src += body
src += "\n".join(line for line in Path("src/boot_guard.cpp").read_text().splitlines() if not line.startswith("#include"))
src += r"""
void poll(int ms,bool good=true){nowUs=int64_t(ms)*1000;boot_guard_poll(good);}
int main(int argc,char** argv){
    assert(argc==2&&verifyRollbackLater());
    int n=std::atoi(argv[1]);
    if(n==1)actual=ESP_OTA_IMG_VALID;
    if(n==2)rc=ESP_ERR_NOT_FOUND;
    if(n==3)failTimer=1;
    if(n==4)failTimer=2;
    if(n==5)failMark=1;
    if(n==9)rc=2;
    boot_guard_begin();
    assert(!attempts&&!resets);
    if(n==1||n==2){assert(!active&&!boot_guard_pending()&&!rollbacks);return 0;}
    assert(boot_guard_pending());
    if(n==3||n==4){assert(rollbacks==1&&!active);return 0;}
    if(n==9){assert(!active);poll(1000);assert(!attempts);return 0;}
    assert(active);
    if(n==6||n==7){
        if(n==7)for(int ms=0;ms<20000;ms+=50)poll(ms,false);
        timerCallback(nullptr);
        assert(resets==1&&boot_guard_pending()&&!attempts);
        poll(20100);assert(!attempts);return 0;
    }
    if(n==8){poll(20000);assert(resets==1&&!attempts);return 0;}
    for(int ms=0;ms<3000;ms+=100)poll(ms);
    poll(3000,false);poll(3100);poll(3800);
    for(int ms=3900;ms<6800;ms+=100)poll(ms);
    assert(active&&!attempts&&boot_guard_pending());
    poll(6800);assert(attempts==1);
    if(n==5){assert(rollbacks==1&&boot_guard_pending());return 0;}
    assert(!active&&!boot_guard_pending()&&actual==ESP_OTA_IMG_VALID);
    poll(6900);assert(attempts==1&&!rollbacks&&!resets);
    timerCallback(nullptr);assert(!resets&&!boot_guard_pending());
}
"""
with tempfile.TemporaryDirectory() as work:
    path=Path(work)/'boot.cpp'
    path.write_text(src)
    subprocess.run(['g++','-std=c++11','-Wall','-Wextra','-Werror','-Iinclude',str(path),'-o',work+'/boot'],check=True)
    for n in range(10):
        subprocess.run([work+'/boot',str(n)],check=True)
print("PASS: 10 boot guard cases with simulated ESP-IDF. No test of the on-device bootloader.")
