#include "pure_ble.h"
#include "capture.h"
#include "zyd_candidate_rx.h"
#include "air6_f1f2.h"
#include "air6_settings.h"
#include "air6_rx.h"
#include "air6_channels.h"
#include "memory_diag.h"
#include <esp_bt_main.h>

#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEScan.h>
#include <BLEClient.h>
#include <BLERemoteService.h>
#include <BLERemoteCharacteristic.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <vector>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

// Arduino-ESP32 2.x Bluedroid stack. All scan/connect/discovery and ATT calls
// run on a worker; no blocking GATT work in the display loop or notify callback.
namespace {
enum class Operation : uint8_t {
    Scan, Target, Connect, Gatt, Read, ReadAll, Subscribe, Disconnect, Clear, Status,
    DecodeEnable, DecodeDisable, Pair, MonitorRetry, Signals, Setting
};
struct Request {
    Operation op;
    char first[37];
    char second[37];
    esp_ble_addr_type_t address_type;
    bool ui;
    uint8_t field,value,lamp_choice,source_mode;
    uint32_t session;
};
struct Log {
    char line[384];
};
QueueHandle_t requests = nullptr;
QueueHandle_t logs = nullptr;
QueueHandle_t scan_snapshot = nullptr;
QueueHandle_t air6_snapshot = nullptr;
QueueHandle_t air6_battery_snapshot = nullptr;
QueueHandle_t f1_live = nullptr;
QueueHandle_t f1_config = nullptr;
std::atomic<bool> ui_pending{false};
std::atomic<bool> restoring{false};
air6_channels::Recovery recovery;
std::atomic<bool> signals_only{false};
std::atomic<BleView> active_view{BleView::Cockpit};
std::atomic<uint8_t> last_field{0},last_request{0},last_read{0};
bool auto_session=false;
bool manual_live=false;
uint32_t extended_since=0;
// Unit preference from the same peer only. No measurements cross a reconnect.
std::atomic<int> peer_units{-1};
bool starting_extended=false;
uint32_t basic_started=0;
std::atomic<uint32_t> framesA0{0},framesA1{0},rawFFF2{0};
std::atomic<bool> gotF1{false},a0AfterF1{false};
std::atomic<unsigned> outstanding{0};
std::atomic<UiRadioPhase> ui_phase{UiRadioPhase::Idle};
std::atomic<uint32_t> dropped{0};
std::atomic<bool> link_up{false};
std::atomic<uint32_t> link_generation{0};
std::atomic<bool> candidate_enabled{false};
std::atomic<uint32_t> candidate_generation{0};
BLEClient* client = nullptr; // worker-owned; reused throughout the session.
std::map<std::string, BLERemoteService*>* discovered_services = nullptr;
bool radio_initialized = false;
std::atomic<uint8_t> monitor_state{0}; // 0 off, 1 starting, 2 extended, 3 no reply
std::atomic<uint8_t> setting_result{0};
BLERemoteCharacteristic* monitor_tx=nullptr; // worker only
uint32_t monitor_started=0,monitor_last=0,monitor_generation=0;
bool monitor_retried=false,setting_pending=false;
uint32_t setting_sent=0;
air6_settings::Field setting_field=air6_settings::Field::Light;
air6_settings::Command setting_command{};
// Only the worker opens a ticket. The callback can only resolve that ticket.
// A delayed callback from another write cannot replace a more recent result.
std::atomic<uint32_t> esc_ticket{0};
uint16_t esc_serial=0;
constexpr uint32_t replyMask=0xf0000000u;

char target[18] = {};
esp_ble_addr_type_t target_type = BLE_ADDR_TYPE_PUBLIC;

void logf(const char* fmt, ...) {
    if (!logs) return;
    Log record{};
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(record.line, sizeof(record.line), fmt, ap);
    va_end(ap);
    if (xQueueSend(logs, &record, 0) != pdTRUE) ++dropped;
}

// Avoid logging an unbounded payload. If truncated, preserve its real length.
void logHeap(const char* stage){char line[180];heap_format(line,sizeof(line),stage);logf("%s",line);}

void logPayload(const char* kind, const char* service, const char* uuid, const uint8_t* data,
                size_t len) {
    constexpr size_t kChunk = 80, kMax = 512;
    static std::atomic<uint32_t> nextPacket{0};
    const uint32_t packet=++nextPacket;
    const size_t total=std::min(len,kMax);
    constexpr char digits[] = "0123456789ABCDEF";
    const uint32_t stamp=millis();
    for(size_t offset=0;offset<total||offset==0;offset+=kChunk){
        char hex[2*kChunk+1]{};
        size_t take=std::min(total-offset,kChunk);
        for(size_t i=0;i<take;++i){uint8_t v=data[offset+i];hex[2*i]=digits[v>>4];hex[2*i+1]=digits[v&15];}
        logf("BLE %s t_ms=%lu packet=%lu service=%s uuid=%s n=%u offset=%u hex=%s%s",
            kind,(unsigned long)stamp,(unsigned long)packet,service,uuid,(unsigned)len,(unsigned)offset,hex,len>kMax?" TRUNCATED":"");
        if(total==0)break;
    }
}

class ClientCallbacks final : public BLEClientCallbacks {
    void onConnect(BLEClient*) override {
        candidate_enabled.store(false);
        framesA0.store(0);framesA1.store(0);rawFFF2.store(0);gotF1.store(false);a0AfterF1.store(false);
        ++candidate_generation;
        ++link_generation;
        link_up.store(true);
    }
    void onDisconnect(BLEClient*) override {
        link_up.store(false);esc_ticket.store(0);
        monitor_state.store(0);setting_result.store(0);
        ++link_generation;
        candidate_enabled.store(false);
        ++candidate_generation;
        logf("BLE DISCONNECTED; notification stream ended");
    }
};
ClientCallbacks client_callbacks;

void printCandidate(const zyd_candidate::Frame& f, void* context) {
    const uint32_t generation=*static_cast<uint32_t*>(context);
    if(!link_up.load()||generation!=link_generation.load())return;
    air6_f1f2::Sample sample{};
    gotF1.store(true);
    sample.frame=f;sample.generation=generation;sample.stamp=millis();sample.valid=true;
    static air6_f1f2::History history; // BLE callback thread only
    history.observe(sample);
    auto q=f.type==zyd_candidate::Frame::Type::Live?f1_live:f1_config;
    if(q)xQueueOverwrite(q,&sample);
    if (f.type == zyd_candidate::Frame::Type::Live) {
        peer_units.store((f.control_word&0x40)?1:0);
        logf("BLE F1F2 t_ms=%lu soc=%u speed_raw_a=%u speed_raw_b=%u voltage_dV=%u current_1_64A=%ld temp_a=%d temp_b=%d trip_tenth_raw=%u odo_tenth_raw=%lu word=0x%04X",
             static_cast<unsigned long>(millis()), static_cast<unsigned>(f.charge_percent),
             static_cast<unsigned>(f.speed_word_a), static_cast<unsigned>(f.speed_word_b),
             static_cast<unsigned>(f.voltage_decivolts), static_cast<long>(f.current_units_1_64a),
             int(f.temperature_a), int(f.temperature_b), unsigned(f.trip_tenth_units),
             static_cast<unsigned long>(f.odometer_tenth_units), unsigned(f.control_word));
    } else {
        logf("BLE F1F2 config_flags=0x%04X mode_values=%u/%u/%u cruise_value=%u",
             unsigned(f.config_flags), unsigned(f.mode_limits[0]), unsigned(f.mode_limits[1]),
             unsigned(f.mode_limits[2]), unsigned(f.cruise_limit));
    }
}

void onNotify(BLERemoteCharacteristic* characteristic, uint8_t* data,
              size_t len, bool notification) {
    // Capture only. Never send a response, do a GATT read, or update UI here.
    const uint32_t generation=link_generation.load();
    auto uuid = characteristic->getUUID().toString();
    auto svc=characteristic->getRemoteService()->getUUID().toString();
    logPayload(notification ? "NOTIFY" : "INDICATE", svc.c_str(), uuid.c_str(), data, len);
    // Keep independent newest CRC-checked A0 and A1 state. No allocation, radio I/O,
    // UI access or proprietary reply in this branch.
    const bool legacy=svc=="0000fff0-0000-1000-8000-00805f9b34fb"&&uuid=="0000fff2-0000-1000-8000-00805f9b34fb";
    const bool extended=svc=="0000f1f0-0000-1000-8000-00805f9b34fb"&&uuid=="0000f1f2-0000-1000-8000-00805f9b34fb";
    if(!legacy&&!extended)return;
    if(air6_snapshot&&air6_battery_snapshot&&link_up.load()&&generation==link_generation.load()){
        if(legacy)++rawFFF2;
        // Independent buffers per characteristic. Accept only complete A0/A1
        // datagrams with their own header, length and CRC, even on a shared stream.
        static air6_rx::Stream streams[2];
        auto& basic=streams[legacy?0:1];
        const uint32_t stamp=millis();
        basic.feed(data,len,generation,stamp,[&](const uint8_t* frame){
            if(!link_up.load()||generation!=link_generation.load())return;
            air6_rx::Sample sample{};
            air6_rx::BatterySample battery{};
            if(air6_rx::parse(frame,25,sample,generation,stamp)){++framesA0;if(gotF1.load())a0AfterF1.store(true);xQueueOverwrite(air6_snapshot,&sample);}
            else if(air6_rx::parse_battery(frame,25,battery,generation,stamp)){++framesA1;xQueueOverwrite(air6_battery_snapshot,&battery);}
        });
    }
    // Separate CRC-validated F1F2 stream; never reinterpret FFF2 packets.
    if (!candidate_enabled.load() || !link_up.load() ||
        uuid != "0000f1f2-0000-1000-8000-00805f9b34fb") return;
    if (svc !=
        "0000f1f0-0000-1000-8000-00805f9b34fb") return;
    uint32_t ticket=esc_ticket.load();
    if(ticket&&!(ticket&replyMask)&&generation==link_generation.load()){
        const auto code=air6_settings::escResponse(data,len,uint16_t(ticket&0xfff));
        if(code!=air6_settings::Result::Idle){
            const auto response=ticket|(uint32_t(code)<<28);
            esc_ticket.compare_exchange_strong(ticket,response);
        }
    }
    // The callback thread exclusively owns this parser; atomic generation
    // invalidates partial frames on connection/opt-in changes.
    static zyd_candidate::Stream candidate;
    static uint32_t seen_generation = 0;
    uint32_t current_generation = candidate_generation.load();
    if (seen_generation != current_generation) {
        candidate.reset();
        seen_generation = current_generation;
    }
    uint32_t packet_generation=generation;
    candidate.feed(data, len, printCandidate,&packet_generation);
}

bool connected() {
    return client != nullptr && client->isConnected();
}

bool initRadio() {
    if (!radio_initialized) {
        logHeap("BLE_before_init");
        BLEDevice::init("Dashboardy");
        radio_initialized = esp_bluedroid_get_status()==ESP_BLUEDROID_STATUS_ENABLED;
        logHeap("BLE_after_init");
        if(!radio_initialized){logf("BLE ERROR radio initialization failed; reboot before retrying");ui_phase.store(UiRadioPhase::Error);return false;}
        logf("BLE radio initialized; waiting for device selection");
    }
    return true;
}

void scan() {
    ui_phase.store(UiRadioPhase::Scanning);
    if (connected()) {
        logf("BLE ERROR disconnect target before scanning");
        ui_phase.store(UiRadioPhase::Error);return;
    }
    if(!initRadio())return;
    logHeap("BLE_before_scan");
    BLEScan* scanner = BLEDevice::getScan();
    if (!scanner) {
        logf("BLE ERROR cannot obtain scanner");
        ui_phase.store(UiRadioPhase::Error);return;
    }
    scanner->setActiveScan(true); // standard discovery scan requests; no ATT writes.
    scanner->setInterval(160);
    scanner->setWindow(80);
    logf("BLE SCAN started: 5 seconds");
    BLEScanResults results = scanner->start(5, false);
    int count = results.getCount();
    // Bound console output in dense RF environments.
    int report = std::min(count, int(UI_NETWORK_MAX));
    UiBleSnapshot snapshot{};snapshot.count=uint8_t(report);
    std::vector<std::pair<int, int>> order;
    order.reserve(count);
    for (int i = 0; i < count; ++i) {
        auto found=results.getDevice(i);
        const bool zyd=found.haveName()&&found.getName().compare(0,4,"ZYD_")==0;
        order.emplace_back(found.getRSSI()+(zyd?512:0), i);
    }
    std::sort(order.rbegin(), order.rend());
    for (int i = 0; i < report; ++i) {
        BLEAdvertisedDevice d = results.getDevice(order[i].second);
        std::string name = d.haveName() ? d.getName() : "(unnamed)";
        if (name.length() > 48) name.resize(48);
        for (char& ch : name) {
            if (static_cast<unsigned char>(ch) < 32 || ch == 127) ch = '?';
        }
        logf("BLE DEVICE address=%s addr_type=%u rssi=%d name=%s",
             d.getAddress().toString().c_str(),
             static_cast<unsigned int>(d.getAddressType()),
             d.getRSSI(), name.c_str());
        auto& item=snapshot.devices[i];
        strlcpy(item.name,name.c_str(),sizeof(item.name));
        strlcpy(item.address,d.getAddress().toString().c_str(),sizeof(item.address));
        item.address_type=static_cast<uint8_t>(d.getAddressType());item.rssi=d.getRSSI();
        // UUIDs and properties are enumerated after explicit connection.
    }
    if(scan_snapshot)xQueueOverwrite(scan_snapshot,&snapshot);
    ui_phase.store(UiRadioPhase::Ready);
    scanner->clearResults();
    logHeap("BLE_after_scan");
    logf("BLE SCAN finished: total=%d reported=%d; select your own device explicitly",
         count, report);
}

void subscribe(const Request& req);
void startMonitor();
void monitorTick();
void submitSetting(const Request& req);
bool targetWasScannedZyd(){
    UiBleSnapshot snapshot{};
    if(!scan_snapshot||xQueuePeek(scan_snapshot,&snapshot,0)!=pdTRUE)return false;
    for(uint8_t i=0;i<snapshot.count;++i){
        const auto& d=snapshot.devices[i];
        if(!strcasecmp(d.address,target)&&d.address_type==uint8_t(target_type)&&
           !strncmp(d.name,"ZYD_",4))return true;
    }
    return false;
}

void connect(bool passive=true,bool returning=false) {
    ui_phase.store(UiRadioPhase::Connecting);
    if (!target[0]) {
        logf("BLE ERROR no target; use ble target <MAC> [public|random]");
        ui_phase.store(UiRadioPhase::Error);return;
    }
    if (connected()) {
        logf("BLE ERROR already connected");
        ui_phase.store(UiRadioPhase::Ready);return;
    }
    if(!initRadio())return;
    logHeap("BLE_before_connect");
    if (!client) {
        client = BLEDevice::createClient();
        if (!client) {
            logf("BLE ERROR cannot create client");
            ui_phase.store(UiRadioPhase::Error);return;
        }
        client->setClientCallbacks(&client_callbacks);
    }
    // Arduino 2.x does not clear GATT services in connect(); invalidate our
    // session cache so the first GATT operation does a fresh discovery.
    discovered_services = nullptr;
    if(!returning)peer_units.store(-1);
    auto_session=false;manual_live=false;signals_only.store(false);starting_extended=false;
    monitor_tx=nullptr;monitor_state.store(0);setting_pending=false;setting_result.store(0);
    logf("BLE CONNECT %s addr_type=%u", target, static_cast<unsigned int>(target_type));
    if (!client->connect(BLEAddress(std::string(target)), target_type)) {
        link_up.store(false);esc_ticket.store(0);
        logf("BLE ERROR connection failed; close official app and check address/type");
        ui_phase.store(UiRadioPhase::Error);return;
    }
    ui_phase.store(UiRadioPhase::Ready);
    logHeap("BLE_after_connect");
    logf("BLE CONNECTED; use ble gatt to enumerate");
    // Only after explicit user selection and connection to a scanned ZYD target.
    // Standard CCCD enable; no application command. Manual subscribe remains
    // available for a known owner-selected device absent from the scan cache.
    if(targetWasScannedZyd()){
        auto_session=true;signals_only.store(passive);
        Request live{};live.op=Operation::Subscribe;
        strlcpy(live.first,"fff0",sizeof(live.first));strlcpy(live.second,"fff2",sizeof(live.second));
        // Original 0.2.6 subscription and default MTU negotiation first.
        logf("BLE AIR6 FFF0/FFF2 first, passive=%d",int(passive));
        subscribe(live);
        if(connected()){
            monitor_generation=link_generation.load();
            basic_started=millis();recovery.reset(basic_started);
            starting_extended=!passive;
        }
    }
}

std::map<std::string, BLERemoteService*>* discoverOnce() {
    // Re-running 2.x getServices() destroys discovered characteristics and
    // registered callbacks. Discover once per explicit connection instead.
    if (!discovered_services && connected()) {
        logHeap("BLE_before_discovery");
        discovered_services = client->getServices();
        logHeap("BLE_after_discovery");
    }
    return discovered_services;
}

void gatt() {
    if (!connected()) {
        logf("BLE ERROR not connected");
        return;
    }
    auto* services = discoverOnce();
    if (!services) { logf("BLE ERROR service discovery failed"); return; }
    for (auto& service_pair : *services) {
        if (!connected()) break;
        BLERemoteService* service = service_pair.second;
        if (!service) continue;
        auto service_uuid = service->getUUID().toString();
        logf("BLE SERVICE uuid=%s", service_uuid.c_str());
        auto* chars = service->getCharacteristicsByHandle();
        if (!chars) continue;
        for (auto& char_pair : *chars) {
            if (!connected()) break;
            BLERemoteCharacteristic* chr = char_pair.second;
            if (!chr) continue;
            // WRITE flags are informational only: there is intentionally no write command.
            logf("BLE CHAR service=%s uuid=%s handle=%u read=%d notify=%d indicate=%d write=%d write_nr=%d",
                 service_uuid.c_str(), chr->getUUID().toString().c_str(),
                 static_cast<unsigned int>(chr->getHandle()), chr->canRead(),
                 chr->canNotify(), chr->canIndicate(), chr->canWrite(),
                 chr->canWriteNoResponse());
        }
    }
    logHeap("BLE_after_gatt");
    logf("BLE GATT enumeration complete (check dropped count)");
}

BLERemoteCharacteristic* resolve(const Request& req) {
    if (!connected()) {
        logf("BLE ERROR not connected");
        return nullptr;
    }
    auto* services = discoverOnce();
    if (!services || !connected()) return nullptr;
    auto service = services->find(BLEUUID(std::string(req.first)).toString());
    if (service == services->end() || !service->second) {
        logf("BLE ERROR service not found or connection ended");
        return nullptr;
    }
    auto* chars = service->second->getCharacteristicsByHandle();
    if (!chars || !connected()) return nullptr;
    auto uuid = BLEUUID(std::string(req.second)).toString();
    BLERemoteCharacteristic* result = nullptr;
    for (const auto& pair : *chars) {
        if (pair.second && pair.second->getUUID().toString() == uuid) {
            if (result) {
                logf("BLE ERROR repeated characteristic UUID: ambiguous selection");
                return nullptr;
            }
            result = pair.second;
        }
    }
    if (!result) logf("BLE ERROR characteristic not found");
    return result;
}

void read(const Request& req) {
    auto* chr = resolve(req);
    if (!chr || !connected()) return;
    if (!chr->canRead()) {
        logf("BLE ERROR characteristic does not advertise READ");
        return;
    }
    std::string value = chr->readValue();
    logPayload("READ", req.first, req.second,
               reinterpret_cast<const uint8_t*>(value.data()), value.size());
}

void readAll() {
    if(!connected()){logf("BLE ERROR not connected");return;}
    auto* services=discoverOnce();
    if(!services){logf("BLE ERROR no services");return;}
    unsigned count=0;
    logf("BLE READALL started (readable characteristics only)");
    for(auto& sp:*services){
        if(!connected()||count>=80)break;
        auto* svc=sp.second;if(!svc)continue;
        auto* chars=svc->getCharacteristicsByHandle();if(!chars)continue;
        for(auto& cp:*chars){
            if(!connected()||count>=80)break;
            auto* chr=cp.second;if(!chr||!chr->canRead())continue;
            ++count;
            auto value=chr->readValue();
            logPayload("READ",svc->getUUID().toString().c_str(),chr->getUUID().toString().c_str(),
              reinterpret_cast<const uint8_t*>(value.data()),value.size());
            vTaskDelay(pdMS_TO_TICKS(75));
        }
    }
    logHeap("BLE_after_readall");
    logf("BLE READALL finished attempted=%u (empty responses may be denied)",count);
}

void subscribe(const Request& req) {
    auto* chr = resolve(req);
    if (!chr || !connected()) return;
    if (!chr->canNotify() && !chr->canIndicate()) {
        logf("BLE ERROR no NOTIFY/INDICATE property");
        return;
    }
    // Standard CCCD (0x2902) subscription can write the descriptor;
    // no proprietary application command or characteristic value is written.
    auto* cccd=chr->getDescriptor(BLEUUID(uint16_t(0x2902)));
    if(cccd)logf("BLE CCCD service=%s uuid=%s handle=%u mode=%s",req.first,req.second,unsigned(cccd->getHandle()),chr->canNotify()?"NOTIFY":"INDICATE");
    else logf("BLE CCCD absent service=%s uuid=%s; local callback only, remote enable unconfirmed",req.first,req.second);
    logHeap("BLE_before_subscribe");
    chr->registerForNotify(onNotify, chr->canNotify(),cccd!=nullptr);
    logHeap("BLE_after_subscribe");
    logf("BLE SUBSCRIBE requested service=%s uuid=%s cccd=%s; await notifications (no remote ACK exposed by Arduino API)",
         req.first, req.second,cccd?"present":"absent");
}

// F1F0/F1F1 is the normal monitor TX found in the owner's app.
// The heartbeat was observed repeatedly in the owner's HCI logs. No generic
// write endpoint. An explicit ESC limit action has its own fixed-size frame.
bool monitorWrite(uint8_t* data,size_t n){
    if(!connected()||!monitor_tx||monitor_generation!=link_generation.load())return false;
    const bool respond=((n==10||n==15)&&monitor_tx->canWrite())||!monitor_tx->canWriteNoResponse();
    if(respond&&!monitor_tx->canWrite())return false;
    monitor_tx->writeValue(data,n,respond);
    return connected();
}
void startMonitor(){
    if(!connected()||!targetWasScannedZyd())return;
    Request tx{};strlcpy(tx.first,"f1f0",sizeof(tx.first));strlcpy(tx.second,"f1f1",sizeof(tx.second));
    monitor_generation=link_generation.load();
    monitor_tx=resolve(tx);
    if(!monitor_tx||(!monitor_tx->canWrite()&&!monitor_tx->canWriteNoResponse())){
        monitor_state.store(3);logf("BLE F1 monitor TX unavailable");return;
    }
    monitor_generation=link_generation.load();monitor_started=millis();monitor_last=monitor_started-500;
    monitor_retried=false;monitor_state.store(1);
    logf("BLE F1 monitor started (normal telemetry heartbeat)");
}
bool readMonitor(air6_f1f2::Sample& l,air6_f1f2::Sample& c){
    const uint32_t g=link_generation.load();
    if(!connected()||!candidate_enabled.load()||!f1_live||!f1_config||
       xQueuePeek(f1_live,&l,0)!=pdTRUE||xQueuePeek(f1_config,&c,0)!=pdTRUE)return false;
    const uint32_t now=millis();
    return g==link_generation.load()&&air6_f1f2::fresh(l,g,now)&&air6_f1f2::fresh(c,g,now);
}
bool stationaryBasic(){
    air6_rx::Sample a{};const auto g=link_generation.load();
    return air6_snapshot&&xQueuePeek(air6_snapshot,&a,0)==pdTRUE&&
        air6_rx::fresh(a,link_up.load(),g,millis())&&!a.motion_raw&&!a.display_speed;
}
// Recovery is limited to the notification subscription of a selected peer.
// It must work even when no A0 sample exists yet. No actuator command here.
void restoreBasic(){
    restoring.store(true);
    Request rx{};strlcpy(rx.first,"fff0",sizeof(rx.first));strlcpy(rx.second,"fff2",sizeof(rx.second));
    // Re-arm the remote CCCD instead of accumulating local registrations.
    auto* chr=resolve(rx);
    if(chr&&connected()&&(chr->canNotify()||chr->canIndicate())){
        auto* desc=chr->getDescriptor(BLEUUID(uint16_t(0x2902)));
        if(desc){
            uint8_t value[2]={0,0};
            desc->writeValue(value,2,true);
            value[0]=chr->canNotify()?1:2;
            if(connected()&&monitor_generation==link_generation.load())desc->writeValue(value,2,true);
        }else logf("BLE FFF2 missing CCCD; try passive reconnect");
    }else if(connected())subscribe(rx);
    recovery.renewed(millis());
    restoring.store(false);
}
void openExtended(){
    signals_only.store(false);
    extended_since=millis();
    starting_extended=false;
    candidate_enabled.store(true);++candidate_generation;
    Request rx{};strlcpy(rx.first,"f1f0",sizeof(rx.first));strlcpy(rx.second,"f1f2",sizeof(rx.second));
    logf("BLE AIR6 adding F1F2 after A0=%lu A1=%lu",(unsigned long)framesA0.load(),(unsigned long)framesA1.load());
    subscribe(rx);startMonitor();
}
// Single worker owns changes of service. The UI only posts its current view.
// Never disconnect while consuming a command or waiting for its readback.
void restoreCockpit(){
    restoring.store(true);++outstanding;
    const auto unit=peer_units.load();
    client->disconnect();
    for(unsigned i=0;i<60&&link_up.load();i++)vTaskDelay(pdMS_TO_TICKS(50));
    if(!link_up.load()&&!connected()){
        peer_units.store(unit);
        connect(true,true);
    }
    --outstanding;restoring.store(false);
}
bool routeStreams(){
    if(!auto_session||setting_pending||ui_pending.load()||outstanding.load())return false;
    const auto view=active_view.load();
    if(view!=BleView::Diagnostics)manual_live=false;
    const bool need=view==BleView::Inspect||manual_live;
    const auto now=millis();
    if(signals_only.load()){
        // No F1 subscription or heartbeat on the ride screen when A0 is available.
        if(need||(!framesA0.load()&&uint32_t(now-basic_started)>=3500)){
            openExtended();recovery.reset(millis());
        }
        return false;
    }
    if(need||starting_extended||!framesA0.load())return false;
    air6_rx::Sample a{};
    if(air6_snapshot)xQueuePeek(air6_snapshot,&a,0);
    if(air6_rx::fresh(a,true,monitor_generation,now)||uint32_t(now-extended_since)<1600)return false;
    logf("BLE AUTO F1 displaced A0, returning to FFF2 on the same peer");
    restoreCockpit();return true;
}
void checkBasic(){
    air6_rx::Sample a{};
    if(air6_snapshot)xQueuePeek(air6_snapshot,&a,0);
    uint32_t now=millis();
    bool valid=air6_rx::fresh(a,true,monitor_generation,now);
    if(starting_extended){
        if(air6_channels::Recovery::startExtended(now-basic_started,valid)){
            openExtended();recovery.reset(millis());
        }
        return;
    }
    if(recovery.due(now,valid,setting_pending||ui_pending.load()||(!signals_only.load()&&gotF1.load()&&framesA0.load()&&!a0AfterF1.load()))){
        logf("BLE A0 missing, renewing FFF2. A0=%lu A1=%lu",(unsigned long)framesA0.load(),(unsigned long)framesA1.load());
        restoreBasic();
    }
}
void monitorTick(){
    if(!connected()||monitor_generation!=link_generation.load()){
        monitor_tx=nullptr;setting_pending=false;return;
    }
    if(routeStreams())return;
    checkBasic();
    if(!candidate_enabled.load()||signals_only.load())return;
    if(!monitor_tx||!connected()||monitor_generation!=link_generation.load())return;
    uint32_t now=millis();
    air6_f1f2::Sample l{},c{};
    const bool full=readMonitor(l,c);
    const bool live_fresh=air6_f1f2::fresh(l,monitor_generation,now);
    if(live_fresh)monitor_state.store(2);
    else if(monitor_state.load()==2){monitor_started=now;monitor_state.store(1);}
    if(setting_pending&&setting_field==air6_settings::Field::EscLimit){
        const auto code=uint8_t(esc_ticket.load()>>28);
        const bool elapsed=uint32_t(now-setting_sent)>3000;
        if(code||elapsed){
            const uint8_t result=elapsed?uint8_t(air6_settings::Result::EscTimeout):code;
            esc_ticket.store(0);setting_pending=false;
            setting_result.store(result);
            logf("BLE ESC response=%u (5 match, 6 mismatch, 7 exception, 12 timeout), no retry",unsigned(result));
        }
    }else if(setting_pending){
        if(full&&air6_settings::confirmed(setting_command,l,c,monitor_generation,setting_sent,now,setting_field)){
            setting_pending=false;setting_result.store(uint8_t(air6_settings::Result::Confirmed));logf("BLE setting confirmed by fresh reply");
        }else if(uint32_t(now-setting_sent)>(air6_settings::ordinary(setting_field)?3000u:5000u)){
            const auto outcome=air6_settings::diagnose(setting_field,last_request.load(),l,c,monitor_generation,setting_sent,now);
            const auto seen=air6_settings::observed(setting_field,l,c);
            last_read.store(seen);setting_pending=false;
            setting_result.store(uint8_t(outcome));
            logf("BLE outcome=%u field=%u wanted=%u observed=%u control=%04X flags=%04X limits=%u/%u/%u",
                 unsigned(outcome),unsigned(setting_field),unsigned(last_request.load()),unsigned(seen),
                 unsigned(l.frame.control_word),unsigned(c.frame.config_flags),unsigned(c.frame.mode_limits[0]),
                 unsigned(c.frame.mode_limits[1]),unsigned(c.frame.mode_limits[2]));
        }
    }
    if(!live_fresh&&uint32_t(now-monitor_started)>8000){
        monitor_state.store(3);return;
    }
    // Normal monitor startup sequence used by the app: exit transfer mode,
    // then heartbeat. Only after a stationary FFF2 frame; never during OTA.
    if(!live_fresh&&!monitor_retried&&uint32_t(now-monitor_started)>2500&&stationaryBasic()){
        monitor_retried=true;
        uint8_t stop[]={0xA5,0xFF,0,0,0,0,0,0x5A};
        for(unsigned i=0;i<5&&connected();i++){if(!stationaryBasic())break;monitorWrite(stop,sizeof(stop));vTaskDelay(pdMS_TO_TICKS(50));}
        uint8_t startup_keep[]={0xA5,0x02,0xFD,0x5A};
        for(unsigned i=0;i<3&&connected();i++){if(!stationaryBasic())break;monitorWrite(startup_keep,sizeof(startup_keep));vTaskDelay(pdMS_TO_TICKS(50));}
        monitor_last=millis();
        logf("BLE F1 normal-monitor initialization attempted");
        return;
    }
    if(uint32_t(now-monitor_last)>=500){
        uint8_t keep[]={0xA5,0x02,0xFD,0x5A};
        monitorWrite(keep,sizeof(keep));monitor_last=now;
    }
}
void submitSetting(const Request& req){
    if(setting_pending)return;
    const auto field=static_cast<air6_settings::Field>(req.field);
    air6_f1f2::Sample l{},c{};air6_settings::Command cmd{};
    air6_rx::Sample a{};
    if(air6_snapshot)xQueuePeek(air6_snapshot,&a,0);
    const bool full=readMonitor(l,c);
    const auto now=millis();
    const bool basic=air6_rx::fresh(a,link_up.load(),monitor_generation,now);
    const bool moving=basic&&(a.motion_raw||a.display_speed);
    const bool parked=air6_settings::parkedFor(field,moving,l,c,monitor_generation,now);
    if(!monitor_tx||!full||!parked||monitor_state.load()!=2||req.session!=monitor_generation||
       l.frame.mode!=req.source_mode||
       !air6_settings::encode(l,c,monitor_generation,now,field,req.value,cmd,req.lamp_choice)){
        setting_result.store(uint8_t(air6_settings::Result::Rejected));logf("BLE setting rejected: check session, motion, mode and LIVE");return;
    }
    setting_result.store(uint8_t(air6_settings::Result::Waiting));
    setting_sent=millis();setting_field=field;setting_command=cmd;
    last_request.store(req.value);last_field.store(req.field);last_read.store(0);
    const bool esc=field==air6_settings::Field::EscLimit;
    if(esc){
        const uint32_t tag=(uint32_t(++esc_serial)<<12)|(uint32_t(req.value)*10);
        esc_ticket.store(tag);
    }
    setting_pending=monitorWrite(cmd.bytes,cmd.size);
    // Keep an immediately due heartbeat from overtaking a configuration write.
    monitor_last=millis();
    if(!setting_pending)esc_ticket.store(0);
    logf("BLE setting field=%u value=%u write=%s",unsigned(req.field),unsigned(req.value),setting_pending?"requested":"failed");
    if(!setting_pending)setting_result.store(uint8_t(air6_settings::Result::Rejected));
}
void runWorker(void*) {
    Request req{};
    while (true) {
        if (xQueueReceive(requests, &req, pdMS_TO_TICKS(50)) != pdTRUE) {monitorTick();continue;}
        switch (req.op) {
        case Operation::Scan: scan(); break;
        case Operation::Signals:{
            if(!connected()||!targetWasScannedZyd()||setting_pending||req.session!=link_generation.load())break;
            if(signals_only.load()){manual_live=true;openExtended();}
            else restoreCockpit();
            break;
        }
        case Operation::MonitorRetry:{
            if(!connected()||!targetWasScannedZyd()||setting_pending)break;
            restoreBasic();
            if(signals_only.load()||!connected())break;
            air6_f1f2::Sample retryLive{},retryConfig{};
            if(monitor_state.load()!=2||!readMonitor(retryLive,retryConfig)){
                openExtended();
            }
            break;
        }
        case Operation::Setting: submitSetting(req);break;
        case Operation::Target:
            if (connected()) {
                logf("BLE ERROR disconnect before changing target");
                break;
            }
            strlcpy(target, req.first, sizeof(target));
            target_type = req.address_type;
            logf("BLE TARGET %s selected; use ble connect explicitly", target);
            break;
        case Operation::Connect: connect(); break;
        case Operation::Pair:
            if(connected()){ui_phase.store(UiRadioPhase::Error);break;}
            strlcpy(target,req.first,sizeof(target));target_type=req.address_type;
            connect();break;
        case Operation::Gatt: gatt(); break;
        case Operation::Read: read(req); break;
        case Operation::ReadAll: readAll(); break;
        case Operation::Subscribe: subscribe(req); break;
        case Operation::Disconnect:
            if (connected()) client->disconnect();
            else logf("BLE already disconnected");
            ui_phase.store(UiRadioPhase::Idle);break;
        case Operation::Clear:
            if (connected()) {
                logf("BLE ERROR disconnect before clearing target");
                break;
            }
            target[0] = '\0';
            logf("BLE TARGET cleared");
            break;
        case Operation::Status:
            logHeap("BLE_status");
            logf("BLE streams A0=%lu A1=%lu passive=%d FFF2=%lu F1=%d A0afterF1=%d",(unsigned long)framesA0.load(),(unsigned long)framesA1.load(),int(signals_only.load()),(unsigned long)rawFFF2.load(),int(gotF1.load()),int(a0AfterF1.load()));
            { auto live=pure_ble_telemetry();
              logf("BLE AIR6 valid_mask=0x%04X mode=%d left=%d right=%d light=%d (values only valid with corresponding mask bits)",unsigned(live.valid_mask),live.mode,live.left,live.right,live.headlight);
              int16_t raw=0;if(pure_ble_motion_raw(raw))logf("BLE AIR6 motion_raw=%d (uncalibrated) speed_test=%d",int(raw),(live.valid_mask&T_SPEED)?int(live.speed_kmh):-1); }
            logf("BLE STATUS target=%s connected=%d initialized=%d candidate_decode=%d",
                 target[0] ? target : "(none)", connected(), radio_initialized, candidate_enabled.load());
            break;
        case Operation::DecodeEnable:
            if (!connected()) {
                logf("BLE ERROR connect to the explicitly selected target first");
                break;
            }
            ++candidate_generation;
            candidate_enabled.store(true);
            logf("BLE CANDIDATE parser enabled; explicitly subscribe to F1F0/F1F2 if found");
            break;
        case Operation::DecodeDisable:
            candidate_enabled.store(false);
            ++candidate_generation;
            logf("BLE CANDIDATE parser disabled");
            break;
        }
        if(req.ui)ui_pending.store(false);
        --outstanding;
        monitorTick();
    }
}

bool isHex(char c) {
    return std::isxdigit(static_cast<unsigned char>(c)) != 0;
}
bool validAddress(const String& input) {
    if (input.length() != 17) return false;
    for (size_t i = 0; i < 17; ++i) {
        if (i % 3 == 2 ? input[i] != ':' : !isHex(input[i])) return false;
    }
    return true;
}
bool validUUID(const String& input) {
    size_t len = input.length();
    if (len != 4 && len != 8 && len != 36) return false;
    for (size_t i = 0; i < len; ++i) {
        bool dash = len == 36 && (i == 8 || i == 13 || i == 18 || i == 23);
        if (dash ? input[i] != '-' : !isHex(input[i])) return false;
    }
    return true;
}

void help() {
    Serial.println("BLE commands: ble scan | ble target <MAC> [public|random] | ble connect");
    Serial.println("  ble gatt | ble readall | ble read <service> <char> | ble subscribe <service> <char>");
    Serial.println("  ble decode on|off (F1F2 extended telemetry)");
    Serial.println("  ble disconnect | ble clear | ble status | ble help");
    Serial.println("BLE monitor and guarded factory settings on the selected device; ESC limit experimental, requires stationary F1 and a known profile.");
}

bool enqueue(const Request& req) {
    ++outstanding;
    if (!requests || xQueueSend(requests, &req, 0) != pdTRUE) {
        --outstanding;
        Serial.println("BLE ERROR worker unavailable or busy; retry after current operation");
        return false;
    }
    return true;
}
} // namespace

void pure_ble_begin() {
    if (requests) return;
    requests = xQueueCreate(6, sizeof(Request));
    logs = xQueueCreate(48, sizeof(Log));
    scan_snapshot=xQueueCreate(1,sizeof(UiBleSnapshot));
    air6_snapshot=xQueueCreate(1,sizeof(air6_rx::Sample));
    air6_battery_snapshot=xQueueCreate(1,sizeof(air6_rx::BatterySample));
    f1_live=xQueueCreate(1,sizeof(air6_f1f2::Sample));
    f1_config=xQueueCreate(1,sizeof(air6_f1f2::Sample));
    if (!requests || !logs || !scan_snapshot || !air6_snapshot || !air6_battery_snapshot || !f1_live || !f1_config ||
        xTaskCreate(runWorker, "pureBLE", 8192, nullptr, 1, nullptr) != pdPASS) {
        if (requests) vQueueDelete(requests);
        if (logs) vQueueDelete(logs);
        if(scan_snapshot)vQueueDelete(scan_snapshot);
        if(air6_snapshot)vQueueDelete(air6_snapshot);
        if(air6_battery_snapshot)vQueueDelete(air6_battery_snapshot);
        if(f1_live)vQueueDelete(f1_live);
        if(f1_config)vQueueDelete(f1_config);
        f1_live=nullptr;f1_config=nullptr;
        scan_snapshot=nullptr;air6_snapshot=nullptr;air6_battery_snapshot=nullptr;
        requests = nullptr;
        logs = nullptr;
        Serial.println("BLE ERROR diagnostics allocation failed (radio not started)");
    }
}

void pure_ble_tick() {
    // Emit at most 2 records per display-loop tick to bound console load.
    if (!logs) return;
    Log record{};
    for (int i = 0; i < 2; ++i) {
        if (xQueueReceive(logs, &record, 0) != pdTRUE) break;
        capture_record(record.line);
        Serial.println(record.line);
    }
    static uint32_t last_report = 0;
    uint32_t now = millis();
    if (now - last_report >= 2000U) {
        last_report = now;
        uint32_t n = dropped.exchange(0);
        if (n) { char summary[96];snprintf(summary,sizeof(summary),"BLE WARNING dropped_logs=%lu",static_cast<unsigned long>(n));capture_record(summary);Serial.println(summary); }
    }
}

BleSubmit pure_ble_submit(const String& command) {
    String line = command;
    line.trim();
    if (line != "ble" && !line.startsWith("ble ") && !line.startsWith("ble\t")) return BleSubmit::Invalid;
    String args[5];
    size_t argc = 0;
    for (size_t i = 0; i < line.length();) {
        while (i < line.length() && isspace(static_cast<unsigned char>(line[i]))) ++i;
        size_t start = i;
        while (i < line.length() && !isspace(static_cast<unsigned char>(line[i]))) ++i;
        if (start == i) break;
        if (argc == 5) { return BleSubmit::Invalid; }
        args[argc++] = line.substring(start, i);
    }
    if (argc < 2 || args[1] == "help") { return BleSubmit::Invalid; }

    Request req{};
    const String& verb = args[1];
    if (argc == 2 && verb == "scan") req.op = Operation::Scan;
    else if (argc == 2 && verb == "connect") req.op = Operation::Connect;
    else if (argc == 2 && verb == "gatt") req.op = Operation::Gatt;
    else if (argc == 2 && verb == "readall") req.op = Operation::ReadAll;
    else if (argc == 2 && verb == "disconnect") req.op = Operation::Disconnect;
    else if (argc == 2 && verb == "clear") req.op = Operation::Clear;
    else if (argc == 2 && verb == "status") req.op = Operation::Status;
    else if (argc == 3 && verb == "decode" && (args[2] == "on" || args[2] == "off"))
        req.op = args[2] == "on" ? Operation::DecodeEnable : Operation::DecodeDisable;
    else if ((argc == 3 || argc == 4) && verb == "target") {
        if (!validAddress(args[2]) || (argc == 4 && args[3] != "public" && args[3] != "random")) {
            return BleSubmit::Invalid;
        }
        req.op = Operation::Target;
        req.address_type = argc == 4 && args[3] == "random" ? BLE_ADDR_TYPE_RANDOM : BLE_ADDR_TYPE_PUBLIC;
        strlcpy(req.first, args[2].c_str(), sizeof(req.first));
    } else if (argc == 4 && (verb == "read" || verb == "subscribe")) {
        if (!validUUID(args[2]) || !validUUID(args[3])) { return BleSubmit::Invalid; }
        req.op = verb == "read" ? Operation::Read : Operation::Subscribe;
        strlcpy(req.first, args[2].c_str(), sizeof(req.first));
        strlcpy(req.second, args[3].c_str(), sizeof(req.second));
    } else {
        return BleSubmit::Invalid;
    }
    return enqueue(req)?BleSubmit::Accepted:BleSubmit::Busy;
}


bool pure_ble_command(const String& command) {
    if(command!="ble"&&!command.startsWith("ble ")&&!command.startsWith("ble\t"))return false;
    if(pure_ble_submit(command)==BleSubmit::Invalid)help();
    return true;
}

void pure_ble_view(BleView view){active_view.store(view);}
bool pure_ble_connected() { return link_up.load(); }
bool pure_ble_busy() { return outstanding.load()!=0; }

UiBleSnapshot pure_ble_ui_snapshot(){
    UiBleSnapshot out{};if(scan_snapshot)xQueuePeek(scan_snapshot,&out,0);
    out.connected=link_up.load();out.phase=ui_phase.load();
    out.monitor_state=monitor_state.load();out.setting_result=setting_result.load();
    air6_f1f2::Sample l{},c{};const uint32_t g=link_generation.load();air6_rx::Sample a{};
    // Take the snapshots independently so a missing channel is identifiable.
    if(air6_snapshot)xQueuePeek(air6_snapshot,&a,0);
    if(f1_live)xQueuePeek(f1_live,&l,0);
    if(f1_config)xQueuePeek(f1_config,&c,0);
    out.session=g;
    if(out.setting_result>=8){out.last_field=last_field.load();out.last_request=last_request.load();out.last_read=last_read.load();}
    out.restoring=restoring.load();out.signals_only=signals_only.load();
    const auto stamp=millis();
    out.basic=air6_rx::fresh(a,out.connected,g,stamp);
    // Publish only state changes. Raw counters would rebuild the LVGL page
    // on every notification, breaking touches in progress.
    if(out.connected){
        if(out.basic)out.signal_trace=SignalTrace::Current;
        else if(framesA0.load())out.signal_trace=gotF1.load()&&!a0AfterF1.load()?SignalTrace::BeforeF1:SignalTrace::Expired;
        else if(framesA1.load())out.signal_trace=SignalTrace::A1Only;
        else if(rawFFF2.load())out.signal_trace=SignalTrace::Packets;
    }
    out.live=out.connected&&candidate_enabled.load()&&air6_f1f2::fresh(l,g,stamp);
    out.config=out.connected&&candidate_enabled.load()&&air6_f1f2::fresh(c,g,stamp);
    out.lamp_hint=out.live?l.lamp_hint:0;
    const bool moving=out.basic&&(a.motion_raw||a.display_speed);
    if(out.setting_result==1)out.block=WriteBlock::Pending;
    else if(!out.live)out.block=WriteBlock::Live;
    else if(!out.config)out.block=WriteBlock::Config;
    else if(moving||l.frame.speed_word_a||l.frame.speed_word_b)out.block=WriteBlock::Motion;
    else if(!air6_settings::advanced_profile(c.frame,0))out.block=WriteBlock::Profile;
    else if(!air6_settings::parkedFor(air6_settings::Field::Units,moving,l,c,g,stamp))out.block=WriteBlock::Standstill;
    else if(out.monitor_state!=2||g!=link_generation.load())out.block=WriteBlock::Monitor;
    else if(!air6_settings::modeMatches(l.frame))out.block=WriteBlock::Conflict;
    else{
        out.control_ready=true;
        if(!l.frame.mode)out.block=WriteBlock::Mode;
        else if(!air6_settings::parkedFor(air6_settings::Field::BootMode,moving,l,c,g,stamp))out.block=WriteBlock::Standstill;
        else{
            out.advanced_ready=air6_settings::advanced_profile(c.frame,l.frame.control_word);
            if(!out.advanced_ready)out.block=l.frame.control_word&0x40?WriteBlock::Metric:WriteBlock::Profile;
        }
    }
    if(ui_pending.load()&&out.phase!=UiRadioPhase::Scanning&&out.phase!=UiRadioPhase::Connecting)out.phase=UiRadioPhase::Connecting;
    return out;
}
bool pure_ble_ui_request(const UiNetAction& action){
    Request req{};req.ui=true;
    switch(action.kind){
      case UiNetKind::BleScan:req.op=Operation::Scan;break;
      case UiNetKind::BleDisconnect:req.op=Operation::Disconnect;break;
      case UiNetKind::BleSignals:req.op=Operation::Signals;req.session=action.session;break;
      case UiNetKind::BleMonitorRetry:req.op=Operation::MonitorRetry;break;
      case UiNetKind::VehicleSetting:req.op=Operation::Setting;req.field=action.setting_field;req.value=action.setting_value;
        req.session=action.session;req.source_mode=action.source_mode;req.lamp_choice=action.lamp_choice;break;
      case UiNetKind::BleConnect:
        if(!validAddress(String(action.address))||action.address_type>3)return false;
        req.op=Operation::Pair;strlcpy(req.first,action.address,sizeof(req.first));req.address_type=static_cast<esp_ble_addr_type_t>(action.address_type);break;
      default:return false;
    }
    bool expected=false;if(!ui_pending.compare_exchange_strong(expected,true))return false;
    if(!enqueue(req)){ui_pending.store(false);ui_phase.store(UiRadioPhase::Error);return false;}return true;
}

Telemetry pure_ble_telemetry(){
    const uint32_t generation=link_generation.load();
    air6_rx::Sample sample{};
    if(air6_snapshot)xQueuePeek(air6_snapshot,&sample,0);
    air6_rx::BatterySample battery{};
    if(air6_battery_snapshot)xQueuePeek(air6_battery_snapshot,&battery,0);
    const bool connected=link_up.load()&&generation==link_generation.load();
    const uint32_t now=millis();
    auto t=air6_rx::snapshot(sample,connected,generation,now);
    air6_rx::apply_battery(battery,t,generation,now);
    int known=peer_units.load();
    if(connected&&(t.valid_mask&T_SPEED)&&known>=0){t.valid_mask|=T_UNITS;t.imperial=known!=0;}
    air6_f1f2::Sample extended{};
    if(candidate_enabled.load()&&f1_live&&xQueuePeek(f1_live,&extended,0)==pdTRUE){
        air6_f1f2::apply(extended,t,generation,now);
        air6_f1f2::Sample config{};
        if(f1_config&&xQueuePeek(f1_config,&config,0)==pdTRUE)
            air6_f1f2::apply_config(config,extended,t,generation,now);
    }
    if(!link_up.load()||generation!=link_generation.load())return Telemetry{};
    return t;
}

bool pure_ble_motion_raw(int16_t& value){
    const uint32_t generation=link_generation.load();
    air6_rx::Sample sample{};
    if(!air6_snapshot||xQueuePeek(air6_snapshot,&sample,0)!=pdTRUE)return false;
    const bool connected=link_up.load()&&generation==link_generation.load();
    if(!air6_rx::fresh(sample,connected,generation,millis()))return false;
    value=sample.motion_raw;return true;
}
