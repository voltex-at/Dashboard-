#include "boot_guard.h"
#include "ota.h"
#include <atomic>
#include <esp_ota_ops.h>
#include <esp_timer.h>
#include <esp_system.h>
#include <sdkconfig.h>

#if !CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE || !CONFIG_APP_ROLLBACK_ENABLE
#error Dashboardy requires a rollback-capable ESP-IDF configuration
#endif

// Strong C symbol overrides the weak default called by initArduino(), before setup().
extern "C" bool verifyRollbackLater() { return true; }

namespace {
enum class Phase : uint8_t { Idle, Testing, Accepting, Failed };
std::atomic<Phase> phase{Phase::Idle};
esp_timer_handle_t deadline=nullptr;
constexpr int64_t kTimeoutUs=20000000;
constexpr int64_t kStabilityUs=3000000;
int64_t startUs=0,goodSince=-1,previous=-1;

void expire(void*){
    // No flash operations on the timer task. A reset of a still-pending
    // slot lets the A/B bootloader choose the last usable image.
    if(phase.exchange(Phase::Failed)!=Phase::Idle)esp_restart();
    else phase.store(Phase::Idle);
}
void failBoot(){
    phase.store(Phase::Failed);
    // On success this never returns. If no fallback is possible, stay
    // inhibited rather than marking an unhealthy slot valid.
    esp_ota_mark_app_invalid_rollback_and_reboot();
}
}

void boot_guard_begin(){
    const auto* part=esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    if(!part){phase.store(Phase::Failed);return;}
    const auto rc=esp_ota_get_state_partition(part,&state);
    if(rc==ESP_ERR_NOT_FOUND)return; // Initial USB boot with empty otadata.
    if(rc!=ESP_OK){phase.store(Phase::Failed);return;}
    if(state==ESP_OTA_IMG_VALID||state==ESP_OTA_IMG_UNDEFINED)return;
    if(state!=ESP_OTA_IMG_PENDING_VERIFY){phase.store(Phase::Failed);return;}
    startUs=esp_timer_get_time();
    phase.store(Phase::Testing);
    esp_timer_create_args_t args{};
    args.callback=expire;
    args.name="ota-startup";
    if(esp_timer_create(&args,&deadline)!=ESP_OK||
       esp_timer_start_once(deadline,kTimeoutUs)!=ESP_OK)failBoot();
}
bool boot_guard_pending(){return phase.load()!=Phase::Idle;}
void boot_guard_poll(bool healthy){
    if(phase.load()!=Phase::Testing)return;
    const auto now=esp_timer_get_time();
    if(now-startUs>=kTimeoutUs){expire(nullptr);return;}
    if(!healthy||previous<0||now-previous>500000)goodSince=-1;
    previous=now;
    if(!healthy)return;
    if(goodSince<0)goodSince=now;
    if(now-goodSince<kStabilityUs)return;
    Phase expected=Phase::Testing;
    if(!phase.compare_exchange_strong(expected,Phase::Accepting))return;
    if(!ota_mark_healthy()){failBoot();return;}
    phase.store(Phase::Idle);
    esp_timer_stop(deadline);
    esp_timer_delete(deadline);
    deadline=nullptr;
}
