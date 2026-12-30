#pragma once
#include <stddef.h>
#include <stdint.h>
#include <cstring>

// Candidate wire-format facts reported by the FlexMate project's documentation
// and captured test data from a related Pure model. Independent implementation;
// this module has no sending API and does not establish Air6 Ultra compatibility.
namespace zyd_candidate {
constexpr size_t kFrameBytes = 25;

struct Frame {
    uint8_t raw[kFrameBytes]{};
    enum class Type : uint8_t { Live, Configuration };
    Type type = Type::Live;
    uint8_t charge_percent = 0;
    uint8_t mode = 0;
    uint16_t speed_word_a = 0;
    uint16_t speed_word_b = 0;
    uint16_t voltage_decivolts = 0;
    int32_t current_units_1_64a = 0;
    int16_t temperature_a = 0;
    int16_t temperature_b = 0;
    uint16_t trip_tenth_units = 0;
    uint32_t odometer_tenth_units = 0;
    uint16_t control_word = 0;
    uint16_t config_flags = 0;
    uint8_t mode_limits[3] = {};
    uint8_t cruise_limit = 0;
};

inline uint16_t checksum(const uint8_t* data, size_t count) {
    // Standard CRC-16/MODBUS: initial FFFF, reflected polynomial A001.
    uint16_t remainder = 0xFFFF;
    for (size_t n = 0; n < count; ++n) {
        remainder ^= data[n];
        for (unsigned bit = 0; bit < 8; ++bit) {
            const bool low = (remainder & 1) != 0;
            remainder >>= 1;
            if (low) remainder ^= 0xA001;
        }
    }
    return remainder;
}

inline uint16_t readBe16(const uint8_t* p) {
    return static_cast<uint16_t>((uint16_t(p[0]) << 8) | p[1]);
}
inline int16_t wireSigned8(uint8_t v) {
    return int16_t(v) - (v & 0x80U ? 256 : 0);
}
inline int32_t wireSigned16(uint16_t v) {
    return int32_t(v) - (v & 0x8000U ? 65536 : 0);
}

inline bool parse(const uint8_t* data, size_t size, Frame& out) {
    if (!data || size != kFrameBytes || data[0] != 0xAB ||
        data[1] > 1 || data[2] != kFrameBytes) return false;
    const uint16_t expected = uint16_t(data[23]) | (uint16_t(data[24]) << 8);
    if (checksum(data, 23) != expected) return false;

    Frame result{};
    if (data[1] == 0) {
        result.type = Frame::Type::Live;
        if (data[5] > 100) return false;
        result.charge_percent = data[5];
        result.mode = data[4];
        result.speed_word_a = readBe16(data + 6);
        result.speed_word_b = readBe16(data + 8);
        result.voltage_decivolts = readBe16(data + 10);
        result.current_units_1_64a = wireSigned16(readBe16(data + 12));
        result.temperature_a = wireSigned8(data[14]);
        result.temperature_b = wireSigned8(data[15]);
        result.trip_tenth_units = readBe16(data + 16);
        result.odometer_tenth_units =
            (uint32_t(data[18]) << 16) | readBe16(data + 19);
        result.control_word = readBe16(data + 21);
    } else {
        result.type = Frame::Type::Configuration;
        result.cruise_limit = data[3];
        for (size_t n = 0; n < 3; ++n) result.mode_limits[n] = data[4 + n];
        result.config_flags = readBe16(data + 10);
    }
    std::memcpy(result.raw,data,kFrameBytes);
    out = result;
    return true;
}

class Stream {
    uint8_t pending_[kFrameBytes] = {};
    size_t used_ = 0;
    void discard(size_t bytes) {
        used_ -= bytes;
        std::memmove(pending_, pending_ + bytes, used_);
    }
public:
    using Receiver = void (*)(const Frame&, void*);
    void reset() { used_ = 0; }
    void feed(const uint8_t* data, size_t count, Receiver receiver, void* context = nullptr) {
        if (!data) return;
        // Fixed-size window handles BLE fragments/combined frames, rejects
        // unsupported headers and checksums, and resynchronizes after noise.
        for (size_t i = 0; i < count; ++i) {
            pending_[used_++] = data[i];
            while (used_) {
                if (pending_[0] != 0xAB ||
                    (used_ >= 2 && pending_[1] > 1) ||
                    (used_ >= 3 && pending_[2] != kFrameBytes)) {
                    discard(1);
                    continue;
                }
                if (used_ < kFrameBytes) break;
                Frame frame{};
                if (parse(pending_, used_, frame)) {
                    reset();
                    if (receiver) receiver(frame, context);
                } else {
                    discard(1);
                }
            }
        }
    }
};
} // namespace zyd_candidate
