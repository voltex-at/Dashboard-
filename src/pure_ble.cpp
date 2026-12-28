#include "pure_ble.h"
#include "zyd_candidate_rx.h"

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
#include <vector>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

// Arduino-ESP32 2.x Bluedroid stack. All scan/connect/discovery and ATT calls
// run on a worker; no blocking GATT work in the display loop or notify callback.
namespace {
enum class Operation : uint8_t {
    Scan, Target, Connect, Gatt, Read, Subscribe, Disconnect, Clear, Status,
    DecodeEnable, DecodeDisable
};
struct Request {
    Operation op;
    char first[37];
    char second[37];
    esp_ble_addr_type_t address_type;
};
struct Log {
    char line[384];
};
QueueHandle_t requests = nullptr;
QueueHandle_t logs = nullptr;
std::atomic<uint32_t> dropped{0};
std::atomic<bool> link_up{false};
std::atomic<bool> candidate_enabled{false};
std::atomic<uint32_t> candidate_generation{0};
BLEClient* client = nullptr; // worker-owned; reused throughout the session.
std::map<std::string, BLERemoteService*>* discovered_services = nullptr;
bool radio_initialized = false;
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
void logPayload(const char* kind, const char* uuid, const uint8_t* data,
                size_t len) {
    constexpr size_t kMaxCapture = 96;
    char hex[2 * kMaxCapture + 1] = {};
    constexpr char digits[] = "0123456789ABCDEF";
    size_t take = std::min(len, kMaxCapture);
    for (size_t i = 0; i < take; ++i) {
        hex[2 * i] = digits[data[i] >> 4];
        hex[2 * i + 1] = digits[data[i] & 15];
    }
    logf("BLE %s t_ms=%lu uuid=%s n=%u hex=%s%s", kind,
         static_cast<unsigned long>(millis()), uuid,
         static_cast<unsigned int>(len), hex, take < len ? " TRUNCATED" : "");
}

class ClientCallbacks final : public BLEClientCallbacks {
    void onConnect(BLEClient*) override {
        candidate_enabled.store(false);
        ++candidate_generation;
        link_up.store(true);
    }
    void onDisconnect(BLEClient*) override {
        link_up.store(false);
        candidate_enabled.store(false);
        ++candidate_generation;
        logf("BLE DISCONNECTED; notification stream ended");
    }
};
ClientCallbacks client_callbacks;

void printCandidate(const zyd_candidate::Frame& f, void*) {
    if (f.type == zyd_candidate::Frame::Type::Live) {
        logf("BLE CANDIDATE_UNVERIFIED t_ms=%lu soc=%u speed_raw_a=%u speed_raw_b=%u voltage_dV=%u current_1_64A=%ld temp_a=%d temp_b=%d trip_tenth_raw=%u odo_tenth_raw=%lu word=0x%04X",
             static_cast<unsigned long>(millis()), static_cast<unsigned>(f.charge_percent),
             static_cast<unsigned>(f.speed_word_a), static_cast<unsigned>(f.speed_word_b),
             static_cast<unsigned>(f.voltage_decivolts), static_cast<long>(f.current_units_1_64a),
             int(f.temperature_a), int(f.temperature_b), unsigned(f.trip_tenth_units),
             static_cast<unsigned long>(f.odometer_tenth_units), unsigned(f.control_word));
    } else {
        logf("BLE CANDIDATE_UNVERIFIED config_flags=0x%04X mode_values=%u/%u/%u cruise_value=%u",
             unsigned(f.config_flags), unsigned(f.mode_limits[0]), unsigned(f.mode_limits[1]),
             unsigned(f.mode_limits[2]), unsigned(f.cruise_limit));
    }
}

void onNotify(BLERemoteCharacteristic* characteristic, uint8_t* data,
              size_t len, bool notification) {
    // Capture only. Never send a response, do a GATT read, or update UI here.
    auto uuid = characteristic->getUUID().toString();
    logPayload(notification ? "NOTIFY" : "INDICATE", uuid.c_str(), data, len);
    // The candidate parser is explicitly opt-in and limited to the reported
    // Pure-family characteristic. It never feeds the production UI.
    if (!candidate_enabled.load() || !link_up.load() ||
        uuid != "0000f1f2-0000-1000-8000-00805f9b34fb") return;
    if (characteristic->getRemoteService()->getUUID().toString() !=
        "0000f1f0-0000-1000-8000-00805f9b34fb") return;
    // The callback thread exclusively owns this parser; atomic generation
    // invalidates partial frames on connection/opt-in changes.
    static zyd_candidate::Stream candidate;
    static uint32_t seen_generation = 0;
    uint32_t current_generation = candidate_generation.load();
    if (seen_generation != current_generation) {
        candidate.reset();
        seen_generation = current_generation;
    }
    candidate.feed(data, len, printCandidate);
}

bool connected() {
    return client != nullptr && client->isConnected();
}

bool initRadio() {
    if (!radio_initialized) {
        BLEDevice::init("Dashboardy");
        radio_initialized = true;
        logf("BLE radio initialized; no protocol writes enabled");
    }
    return true;
}

void scan() {
    if (connected()) {
        logf("BLE ERROR disconnect target before scanning");
        return;
    }
    initRadio();
    BLEScan* scanner = BLEDevice::getScan();
    if (!scanner) {
        logf("BLE ERROR cannot obtain scanner");
        return;
    }
    scanner->setActiveScan(true); // standard discovery scan requests; no ATT writes.
    scanner->setInterval(160);
    scanner->setWindow(80);
    logf("BLE SCAN started: 5 seconds");
    BLEScanResults results = scanner->start(5, false);
    int count = results.getCount();
    // Bound console output in dense RF environments.
    int report = std::min(count, 20);
    std::vector<std::pair<int, int>> order;
    order.reserve(count);
    for (int i = 0; i < count; ++i) {
        order.emplace_back(results.getDevice(i).getRSSI(), i);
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
        // UUIDs and properties are enumerated after explicit connection.
    }
    scanner->clearResults();
    logf("BLE SCAN finished: total=%d reported=%d; select your own device explicitly",
         count, report);
}

void connect() {
    if (!target[0]) {
        logf("BLE ERROR no target; use ble target <MAC> [public|random]");
        return;
    }
    if (connected()) {
        logf("BLE ERROR already connected");
        return;
    }
    initRadio();
    if (!client) {
        client = BLEDevice::createClient();
        if (!client) {
            logf("BLE ERROR cannot create client");
            return;
        }
        client->setClientCallbacks(&client_callbacks);
    }
    // Arduino 2.x does not clear GATT services in connect(); invalidate our
    // session cache so the first GATT operation does a fresh discovery.
    discovered_services = nullptr;
    logf("BLE CONNECT %s addr_type=%u", target, static_cast<unsigned int>(target_type));
    if (!client->connect(BLEAddress(std::string(target)), target_type)) {
        link_up.store(false);
        logf("BLE ERROR connection failed; close official app and check address/type");
        return;
    }
    logf("BLE CONNECTED; use ble gatt to enumerate");
}

std::map<std::string, BLERemoteService*>* discoverOnce() {
    // Re-running 2.x getServices() destroys discovered characteristics and
    // registered callbacks. Discover once per explicit connection instead.
    if (!discovered_services && connected()) {
        discovered_services = client->getServices();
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
    logPayload("READ", req.second,
               reinterpret_cast<const uint8_t*>(value.data()), value.size());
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
    chr->registerForNotify(onNotify, chr->canNotify());
    logf("BLE SUBSCRIBE requested service=%s uuid=%s; await notifications",
         req.first, req.second);
}

void runWorker(void*) {
    Request req{};
    while (true) {
        if (xQueueReceive(requests, &req, portMAX_DELAY) != pdTRUE) continue;
        switch (req.op) {
        case Operation::Scan: scan(); break;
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
        case Operation::Gatt: gatt(); break;
        case Operation::Read: read(req); break;
        case Operation::Subscribe: subscribe(req); break;
        case Operation::Disconnect:
            if (connected()) client->disconnect();
            else logf("BLE already disconnected");
            break;
        case Operation::Clear:
            if (connected()) {
                logf("BLE ERROR disconnect before clearing target");
                break;
            }
            target[0] = '\0';
            logf("BLE TARGET cleared");
            break;
        case Operation::Status:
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
            logf("BLE CANDIDATE parser enabled (unverified, console only); explicitly subscribe to F1F0/F1F2 if found");
            break;
        case Operation::DecodeDisable:
            candidate_enabled.store(false);
            ++candidate_generation;
            logf("BLE CANDIDATE parser disabled");
            break;
        }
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
    Serial.println("  ble gatt | ble read <service> <char> | ble subscribe <service> <char>");
    Serial.println("  ble decode on|off (unverified diagnostic parse only)");
    Serial.println("  ble disconnect | ble clear | ble status | ble help");
    Serial.println("BLE diagnostics only. No application-level writes, pairing bypass or auto-connect.");
}

bool enqueue(const Request& req) {
    if (!requests || xQueueSend(requests, &req, 0) != pdTRUE) {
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
    if (!requests || !logs ||
        xTaskCreate(runWorker, "pureBLE", 8192, nullptr, 1, nullptr) != pdPASS) {
        if (requests) vQueueDelete(requests);
        if (logs) vQueueDelete(logs);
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
        Serial.println(record.line);
    }
    static uint32_t last_report = 0;
    uint32_t now = millis();
    if (now - last_report >= 2000U) {
        last_report = now;
        uint32_t n = dropped.exchange(0);
        if (n) Serial.printf("BLE WARNING dropped_logs=%lu\n", static_cast<unsigned long>(n));
    }
}

bool pure_ble_command(const String& command) {
    String line = command;
    line.trim();
    if (line != "ble" && !line.startsWith("ble ") && !line.startsWith("ble\t")) return false;
    String args[5];
    size_t argc = 0;
    for (size_t i = 0; i < line.length();) {
        while (i < line.length() && isspace(static_cast<unsigned char>(line[i]))) ++i;
        size_t start = i;
        while (i < line.length() && !isspace(static_cast<unsigned char>(line[i]))) ++i;
        if (start == i) break;
        if (argc == 5) { help(); return true; }
        args[argc++] = line.substring(start, i);
    }
    if (argc < 2 || args[1] == "help") { help(); return true; }

    Request req{};
    const String& verb = args[1];
    if (argc == 2 && verb == "scan") req.op = Operation::Scan;
    else if (argc == 2 && verb == "connect") req.op = Operation::Connect;
    else if (argc == 2 && verb == "gatt") req.op = Operation::Gatt;
    else if (argc == 2 && verb == "disconnect") req.op = Operation::Disconnect;
    else if (argc == 2 && verb == "clear") req.op = Operation::Clear;
    else if (argc == 2 && verb == "status") req.op = Operation::Status;
    else if (argc == 3 && verb == "decode" && (args[2] == "on" || args[2] == "off"))
        req.op = args[2] == "on" ? Operation::DecodeEnable : Operation::DecodeDisable;
    else if ((argc == 3 || argc == 4) && verb == "target") {
        if (!validAddress(args[2]) || (argc == 4 && args[3] != "public" && args[3] != "random")) {
            help(); return true;
        }
        req.op = Operation::Target;
        req.address_type = argc == 4 && args[3] == "random" ? BLE_ADDR_TYPE_RANDOM : BLE_ADDR_TYPE_PUBLIC;
        strlcpy(req.first, args[2].c_str(), sizeof(req.first));
    } else if (argc == 4 && (verb == "read" || verb == "subscribe")) {
        if (!validUUID(args[2]) || !validUUID(args[3])) { help(); return true; }
        req.op = verb == "read" ? Operation::Read : Operation::Subscribe;
        strlcpy(req.first, args[2].c_str(), sizeof(req.first));
        strlcpy(req.second, args[3].c_str(), sizeof(req.second));
    } else {
        help();
        return true;
    }
    enqueue(req);
    return true;
}

bool pure_ble_connected() { return link_up.load(); }
