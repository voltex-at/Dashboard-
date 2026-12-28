#include "zyd_candidate_rx.h"
#include <cassert>
#include <vector>
#include <array>
#include <algorithm>
using namespace zyd_candidate;

void collect(const Frame& f, void* target) {
    static_cast<std::vector<Frame>*>(target)->push_back(f);
}

void seal(std::array<uint8_t, kFrameBytes>& data) {
    uint16_t crc = checksum(data.data(), data.size() - 2);
    data[23] = uint8_t(crc);
    data[24] = uint8_t(crc >> 8);
}

int main() {
    // Published related-Pure capture (factual sample, not the Ultra):
    // FlexMate ProtocolTest.kt, itself citing Erup captures.
    const std::array<uint8_t, kFrameBytes> observed = {
        0xAB,0x00,0x19,0x01,0x02,0x62,0x00,0x64,0x00,0x64,
        0x01,0x9C,0,0,0x16,0x16,0,0,0,0,0x18,0x0C,0x02,0x06,0xDF
    };
    Frame f{};
    assert(checksum(reinterpret_cast<const uint8_t*>("123456789"),9) == 0x4B37);
    assert(parse(observed.data(), observed.size(), f));
    assert(f.type == Frame::Type::Live && f.charge_percent == 98);
    assert(f.speed_word_a == 100 && f.speed_word_b == 100);
    assert(f.voltage_decivolts == 412 && f.current_units_1_64a == 0);
    assert(f.temperature_a == 22 && f.temperature_b == 22);
    assert(f.odometer_tenth_units == 24 && f.control_word == 0x0C02);

    auto changed = observed;
    changed[12] = 0xFF; changed[13] = 0x80;
    changed[14] = 0xFB; changed[15] = 0x03;
    seal(changed);
    assert(parse(changed.data(),changed.size(),f));
    assert(f.current_units_1_64a == -128 && f.temperature_a == -5 && f.temperature_b == 3);

    auto impossible = changed;
    impossible[5] = 101;
    seal(impossible);
    assert(!parse(impossible.data(),impossible.size(),f));
    assert(!parse(observed.data(), observed.size()-1, f));

    auto config = observed;
    config[1] = 1; config[4] = 6; config[5] = 15; config[6] = 25;
    config[10] = 0x10; config[11] = 0x00;
    seal(config);
    assert(parse(config.data(),config.size(),f));
    assert(f.type == Frame::Type::Configuration && f.mode_limits[2] == 25);
    assert(f.config_flags == 0x1000);

    auto corrupt = observed; corrupt[12] ^= 0x10;
    std::vector<uint8_t> raw = {0xAB,0xE0,0xAB,0x00,0x19,0x77,0x88};
    for (auto* p : {&corrupt,&changed,&config}) raw.insert(raw.end(),p->begin(),p->end());
    raw.insert(raw.end(),observed.begin(),observed.end());
    std::vector<Frame> decoded;
    Stream s;
    for (size_t i = 0; i < raw.size(); i += 7)
        s.feed(raw.data()+i,std::min(size_t(7),raw.size()-i),collect,&decoded);
    assert(decoded.size() == 3);
    assert(decoded[0].current_units_1_64a == -128);
    assert(decoded[1].type == Frame::Type::Configuration);
    assert(decoded[2].charge_percent == 98);

    s.feed(observed.data(), 3, collect, &decoded);
    s.reset();
    s.feed(observed.data()+3, 22, collect, &decoded);
    assert(decoded.size() == 3);
    s.feed(observed.data(), 25, collect, &decoded);
    assert(decoded.size() == 4);
}
